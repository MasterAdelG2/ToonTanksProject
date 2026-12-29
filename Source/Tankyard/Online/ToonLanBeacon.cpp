#include "Online/ToonLanBeacon.h"

#include "Common/UdpSocketBuilder.h"
#include "HAL/PlatformTime.h"
#include "IPAddress.h"
#include "SocketSubsystem.h"
#include "Sockets.h"
#include "Tankyard.h"

// ---------------------------------------------------------------------------------------------
// Wire format
// ---------------------------------------------------------------------------------------------

namespace ToonLanProtocol
{
	constexpr uint8 Magic[4] = { 'T', 'O', 'O', 'N' };
	constexpr uint8 TypeQuery = 1;
	constexpr uint8 TypeReply = 2;
	constexpr int32 MaxTextBytes = 64;

	class FWriter
	{
	public:
		FWriter(uint8 Type)
		{
			Bytes.Append(Magic, UE_ARRAY_COUNT(Magic));
			Byte(Version);
			Byte(Type);
		}

		void Byte(uint8 Value) { Bytes.Add(Value); }
		void Short(uint16 Value) { Byte(Value >> 8); Byte(Value & 0xff); }
		void Int(uint32 Value) { Short(Value >> 16); Short(Value & 0xffff); }

		void Text(const FString& Value)
		{
			FTCHARToUTF8 Utf8(*Value);
			int32 Length = FMath::Min(Utf8.Length(), MaxTextBytes);
			// Do not cut a character in half.
			while (Length > 0 && Length < Utf8.Length() && (uint8(Utf8.Get()[Length]) & 0xC0) == 0x80)
			{
				--Length;
			}
			Byte(uint8(Length));
			Bytes.Append(reinterpret_cast<const uint8*>(Utf8.Get()), Length);
		}

		TArray<uint8> Bytes;
	};

	/** Every read checks the remaining size: these packets come from strangers. */
	class FReader
	{
	public:
		FReader(TConstArrayView<uint8> InBytes, uint8 ExpectedType)
			: Bytes(InBytes)
		{
			for (const uint8 Expected : Magic)
			{
				bOk &= Byte() == Expected;
			}
			bOk &= Byte() == Version;
			bOk &= Byte() == ExpectedType;
		}

		uint8 Byte()
		{
			if (!Bytes.IsValidIndex(Offset))
			{
				bOk = false;
				return 0;
			}
			return Bytes[Offset++];
		}
		uint16 Short() { const uint16 High = Byte(); return uint16((High << 8) | Byte()); }
		uint32 Int() { const uint32 High = Short(); return (High << 16) | Short(); }

		FString Text()
		{
			const int32 Length = Byte();
			if (!bOk || Length > MaxTextBytes || Offset + Length > Bytes.Num())
			{
				bOk = false;
				return FString();
			}
			const FUTF8ToTCHAR Converted(reinterpret_cast<const ANSICHAR*>(Bytes.GetData() + Offset), Length);
			Offset += Length;

			FString Result;
			for (int32 Index = 0; Index < Converted.Length(); ++Index)
			{
				const TCHAR Char = Converted.Get()[Index];
				if (!FChar::IsControl(Char))
				{
					Result.AppendChar(Char);
				}
			}
			return Result;
		}

		bool IsOk() const { return bOk; }

	private:
		TConstArrayView<uint8> Bytes;
		int32 Offset = 0;
		bool bOk = true;
	};

	TArray<uint8> MakeQuery(uint32 Nonce)
	{
		FWriter Writer(TypeQuery);
		Writer.Int(Nonce);
		return MoveTemp(Writer.Bytes);
	}

	TArray<uint8> MakeReply(uint32 Nonce, const FToonLanAdvert& Advert)
	{
		FWriter Writer(TypeReply);
		Writer.Int(Nonce);
		Writer.Int(Advert.MatchId);
		Writer.Short(Advert.GamePort);
		Writer.Byte(Advert.Players);
		Writer.Byte(Advert.MaxPlayers);
		Writer.Byte(Advert.bFighting ? 1 : 0);
		Writer.Text(Advert.HostName);
		Writer.Text(Advert.ArenaName);
		return MoveTemp(Writer.Bytes);
	}

	bool ReadQuery(TConstArrayView<uint8> Packet, uint32& OutNonce)
	{
		FReader Reader(Packet, TypeQuery);
		OutNonce = Reader.Int();
		return Reader.IsOk();
	}

	bool ReadReply(TConstArrayView<uint8> Packet, uint32& OutNonce, FToonLanAdvert& OutAdvert)
	{
		FReader Reader(Packet, TypeReply);
		OutNonce = Reader.Int();
		OutAdvert.MatchId = Reader.Int();
		OutAdvert.GamePort = Reader.Short();
		OutAdvert.Players = Reader.Byte();
		OutAdvert.MaxPlayers = Reader.Byte();
		OutAdvert.bFighting = Reader.Byte() != 0;
		OutAdvert.HostName = Reader.Text();
		OutAdvert.ArenaName = Reader.Text();
		return Reader.IsOk() && OutAdvert.GamePort != 0;
	}
}

// ---------------------------------------------------------------------------------------------
// Sockets
// ---------------------------------------------------------------------------------------------

namespace
{
	constexpr double BroadcastInterval = 1.0;
	constexpr double ForgetAfter = 5.0;
	constexpr double SweepInterval = 5.0;
	constexpr int32 SweepPerTick = 24;
	constexpr int32 MaxPacketsPerTick = 64;
	constexpr int32 MaxListings = 32;

	ISocketSubsystem* GetSockets()
	{
		return ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	}

	void CloseSocket(FSocket*& Socket)
	{
		if (Socket)
		{
			Socket->Close();
			GetSockets()->DestroySocket(Socket);
			Socket = nullptr;
		}
	}

	/** Loopback and self-assigned addresses are no use to other phones. */
	bool IsReachable(uint32 Ip)
	{
		const uint32 First = Ip >> 24;
		const uint32 Second = (Ip >> 16) & 0xff;
		return Ip != 0 && First != 127 && !(First == 169 && Second == 254);
	}

	/** Home routers and hotspots first, then other private ranges, then the rest (mobile data). */
	int32 AddressRank(uint32 Ip)
	{
		const uint32 First = Ip >> 24;
		const uint32 Second = (Ip >> 16) & 0xff;
		if (First == 192 && Second == 168) { return 0; }
		if (First == 10) { return 1; }
		if (First == 172 && Second >= 16 && Second < 32) { return 2; }
		return 3;
	}

	TArray<uint32> GetLocalIps()
	{
		TArray<uint32> Result;
		TArray<TSharedPtr<FInternetAddr>> Adapters;
		if (GetSockets()->GetLocalAdapterAddresses(Adapters))
		{
			for (const TSharedPtr<FInternetAddr>& Adapter : Adapters)
			{
				if (Adapter.IsValid() && Adapter->GetProtocolType() == FNetworkProtocolTypes::IPv4)
				{
					uint32 Ip = 0;
					Adapter->GetIp(Ip);
					if (IsReachable(Ip))
					{
						Result.AddUnique(Ip);
					}
				}
			}
		}
		Result.StableSort([](uint32 A, uint32 B) { return AddressRank(A) < AddressRank(B); });
		return Result;
	}

	FString IpToString(uint32 Ip)
	{
		return FString::Printf(TEXT("%u.%u.%u.%u"), Ip >> 24, (Ip >> 16) & 0xff, (Ip >> 8) & 0xff, Ip & 0xff);
	}
}

FToonLanBeacon::~FToonLanBeacon()
{
	StopHosting();
	StopSearching();
}

TArray<FString> FToonLanBeacon::GetLocalAddresses()
{
	TArray<FString> Result;
	for (const uint32 Ip : GetLocalIps())
	{
		if (AddressRank(Ip) < 3)
		{
			Result.Add(IpToString(Ip));
		}
	}
	return Result;
}

bool FToonLanBeacon::StartHosting(int32 BasePort)
{
	StopHosting();
	for (int32 Offset = 0; Offset < PortsToTry && !HostSocket; ++Offset)
	{
		HostSocket = FUdpSocketBuilder(TEXT("ToonLanHost")).AsNonBlocking().WithBroadcast().BoundToPort(uint16(BasePort + Offset)).Build();
	}
	if (!HostSocket)
	{
		UE_LOG(LogToon, Warning, TEXT("LAN: no free discovery port from %d. Others can still join by IP."), BasePort);
		return false;
	}
	Advert.MatchId = GetTypeHash(FGuid::NewGuid());
	UE_LOG(LogToon, Log, TEXT("LAN: answering discovery on UDP %d"), HostSocket->GetPortNo());
	return true;
}

void FToonLanBeacon::StopHosting()
{
	CloseSocket(HostSocket);
}

bool FToonLanBeacon::StartSearching(int32 BasePort)
{
	if (SearchSocket)
	{
		return true;
	}
	DiscoveryPort = BasePort;
	SearchSocket = FUdpSocketBuilder(TEXT("ToonLanSearch")).AsNonBlocking().WithBroadcast().Build();
	if (!SearchSocket)
	{
		UE_LOG(LogToon, Warning, TEXT("LAN: could not open a search socket"));
		return false;
	}
	Refresh();
	return true;
}

void FToonLanBeacon::StopSearching()
{
	CloseSocket(SearchSocket);
	Listings.Reset();
	Seen.Reset();
	SweepQueue.Reset();
	SentAt.Reset();
}

void FToonLanBeacon::Refresh()
{
	NextBroadcast = 0.;
	NextSweep = 0.;
	SweepQueue.Reset();
}

void FToonLanBeacon::StartSweep(double Now)
{
	NextSweep = Now + SweepInterval;
	for (const uint32 Ip : GetLocalIps())
	{
		// Never sweep a public network.
		if (AddressRank(Ip) == 3)
		{
			continue;
		}
		const uint32 Network = Ip & 0xffffff00;
		// The likeliest host is the hotspot itself, then its neighbours.
		SweepQueue.AddUnique(Network | 1);
		for (uint32 Host = 2; Host < 255; ++Host)
		{
			SweepQueue.AddUnique(Network | Host);
		}
	}
}

void FToonLanBeacon::SendQuery(uint32 HostOrderIp, int32 Port, double Now)
{
	const uint32 Nonce = NextNonce++;
	const TArray<uint8> Packet = ToonLanProtocol::MakeQuery(Nonce);

	const TSharedRef<FInternetAddr> Target = GetSockets()->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
	Target->SetIp(HostOrderIp);
	Target->SetPort(Port);

	int32 Sent = 0;
	SearchSocket->SendTo(Packet.GetData(), Packet.Num(), Sent, *Target);
	SentAt.Add(Nonce, Now);
}

bool FToonLanBeacon::Tick(double Now)
{
	if (HostSocket)
	{
		TickHost();
	}
	return SearchSocket ? TickSearch(Now) : false;
}

void FToonLanBeacon::TickHost()
{
	uint8 Buffer[ToonLanProtocol::MaxPacketSize];
	const TSharedRef<FInternetAddr> Sender = GetSockets()->CreateInternetAddr(FNetworkProtocolTypes::IPv4);

	uint32 PendingSize = 0;
	for (int32 Count = 0; Count < MaxPacketsPerTick && HostSocket->HasPendingData(PendingSize); ++Count)
	{
		int32 Read = 0;
		uint32 Nonce = 0;
		if (HostSocket->RecvFrom(Buffer, sizeof(Buffer), Read, *Sender) && Read > 0
			&& ToonLanProtocol::ReadQuery(MakeArrayView(Buffer, Read), Nonce))
		{
			const TArray<uint8> Reply = ToonLanProtocol::MakeReply(Nonce, Advert);
			int32 Sent = 0;
			HostSocket->SendTo(Reply.GetData(), Reply.Num(), Sent, *Sender);
		}
	}
}

bool FToonLanBeacon::TickSearch(double Now)
{
	bool bChanged = false;

	if (Now >= NextBroadcast)
	{
		NextBroadcast = Now + BroadcastInterval;

		// Forget questions nobody answered.
		for (auto It = SentAt.CreateIterator(); It; ++It)
		{
			if (Now - It.Value() > ForgetAfter)
			{
				It.RemoveCurrent();
			}
		}

		for (int32 Offset = 0; Offset < PortsToTry; ++Offset)
		{
			const int32 Port = DiscoveryPort + Offset;
			SendQuery(0xffffffff, Port, Now);
			for (const uint32 Ip : GetLocalIps())
			{
				SendQuery(Ip | 0xff, Port, Now);
			}
#if PLATFORM_DESKTOP
			SendQuery(0x7f000001, Port, Now); // another copy on this PC
#endif
		}

		// Keep known hosts fresh on networks that drop broadcasts.
		for (const FToonGameListing& Listing : Listings)
		{
			FString Ip;
			if (Listing.Address.Split(TEXT(":"), &Ip, nullptr))
			{
				const TSharedRef<FInternetAddr> Known = GetSockets()->CreateInternetAddr(FNetworkProtocolTypes::IPv4);
				bool bValid = false;
				Known->SetIp(*Ip, bValid);
				if (bValid)
				{
					uint32 KnownIp = 0;
					Known->GetIp(KnownIp);
					SendQuery(KnownIp, DiscoveryPort, Now);
				}
			}
		}
	}

	// Again and again: Wi-Fi loses such packets easily, and a host may only be there since a moment ago.
	if (SweepQueue.IsEmpty() && Now >= NextSweep)
	{
		StartSweep(Now);
	}
	for (int32 Count = 0; Count < SweepPerTick && !SweepQueue.IsEmpty(); ++Count)
	{
		const uint32 Ip = SweepQueue[0];
		SweepQueue.RemoveAt(0, EAllowShrinking::No);
		SendQuery(Ip, DiscoveryPort, Now);
	}

	uint8 Buffer[ToonLanProtocol::MaxPacketSize];
	const TSharedRef<FInternetAddr> Sender = GetSockets()->CreateInternetAddr(FNetworkProtocolTypes::IPv4);

	uint32 PendingSize = 0;
	for (int32 Count = 0; Count < MaxPacketsPerTick && SearchSocket->HasPendingData(PendingSize); ++Count)
	{
		int32 Read = 0;
		uint32 Nonce = 0;
		FToonLanAdvert Heard;
		if (!SearchSocket->RecvFrom(Buffer, sizeof(Buffer), Read, *Sender) || Read <= 0
			|| !ToonLanProtocol::ReadReply(MakeArrayView(Buffer, Read), Nonce, Heard))
		{
			continue;
		}

		// Only accept answers to questions we asked.
		const double* AskedAt = SentAt.Find(Nonce);
		if (!AskedAt)
		{
			continue;
		}

		int32 Index = Seen.IndexOfByPredicate([&Heard](const FSeen& Item) { return Item.MatchId == Heard.MatchId; });
		if (Index == INDEX_NONE)
		{
			if (Listings.Num() >= MaxListings)
			{
				continue;
			}
			Index = Listings.AddDefaulted();
			Seen.AddDefaulted();
			Seen[Index].MatchId = Heard.MatchId;
			Listings[Index].Id = FString::Printf(TEXT("lan-%08x"), Heard.MatchId);
			// Keep the first address that answered: it is known to work.
			Listings[Index].Address = FString::Printf(TEXT("%s:%d"), *Sender->ToString(false), Heard.GamePort);
			bChanged = true;
			UE_LOG(LogToon, Log, TEXT("LAN: found '%s' at %s"), *Heard.HostName, *Listings[Index].Address);
		}

		FToonGameListing& Listing = Listings[Index];
		const int32 Ping = FMath::Max(1, FMath::RoundToInt32((Now - *AskedAt) * 1000.));
		bChanged |= Listing.HostName != Heard.HostName || Listing.ArenaName != Heard.ArenaName || Listing.Players != Heard.Players
			|| Listing.MaxPlayers != Heard.MaxPlayers || Listing.bFighting != Heard.bFighting;

		Listing.HostName = Heard.HostName;
		Listing.ArenaName = Heard.ArenaName;
		Listing.Players = Heard.Players;
		Listing.MaxPlayers = Heard.MaxPlayers;
		Listing.bFighting = Heard.bFighting;
		Listing.PingMs = Listing.PingMs < 0 ? Ping : (Listing.PingMs * 3 + Ping) / 4;
		Seen[Index].LastHeard = Now;
	}

	for (int32 Index = Seen.Num() - 1; Index >= 0; --Index)
	{
		if (Now - Seen[Index].LastHeard > ForgetAfter)
		{
			Seen.RemoveAt(Index);
			Listings.RemoveAt(Index);
			bChanged = true;
		}
	}

	return bChanged;
}
