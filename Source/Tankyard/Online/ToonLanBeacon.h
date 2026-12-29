// Finds matches on the same Wi-Fi or phone hotspot.
//
// The engine's own LAN beacon only broadcasts, and many routers and phone hotspots drop broadcasts.
// This one broadcasts and also asks every address on the local /24 network directly, and the host
// always answers the asking phone directly.

#pragma once

#include "CoreMinimal.h"
#include "Core/ToonTypes.h"

class FInternetAddr;
class FSocket;

/** What a host tells the phones around it. */
struct FToonLanAdvert
{
	/** Random per match. Lets a phone that hears the host on two networks show it once. */
	uint32 MatchId = 0;
	uint16 GamePort = 7777;
	uint8 Players = 0;
	uint8 MaxPlayers = 0;
	bool bFighting = false;
	FString HostName;
	FString ArenaName;
};

/** The wire format. Kept free of sockets so it can be unit tested. */
namespace ToonLanProtocol
{
	/** Raise this when a change stops old and new builds from playing together. */
	constexpr uint8 Version = 9;
	constexpr int32 MaxPacketSize = 256;

	TANKYARD_API TArray<uint8> MakeQuery(uint32 Nonce);
	TANKYARD_API TArray<uint8> MakeReply(uint32 Nonce, const FToonLanAdvert& Advert);

	/** These return false for anything that is not a well-formed packet of ours. */
	TANKYARD_API bool ReadQuery(TConstArrayView<uint8> Packet, uint32& OutNonce);
	TANKYARD_API bool ReadReply(TConstArrayView<uint8> Packet, uint32& OutNonce, FToonLanAdvert& OutAdvert);
}

class FToonLanBeacon
{
public:
	~FToonLanBeacon();

	// ---- Host ----

	bool StartHosting(int32 BasePort);
	void StopHosting();
	bool IsHosting() const { return HostSocket != nullptr; }

	FToonLanAdvert Advert;

	// ---- Phone looking for a match ----

	bool StartSearching(int32 BasePort);
	void StopSearching();
	bool IsSearching() const { return SearchSocket != nullptr; }

	/** Asks every address nearby once more. */
	void Refresh();

	const TArray<FToonGameListing>& GetListings() const { return Listings; }

	/** Call every frame. Returns true when the list changed. */
	bool Tick(double Now);

	/** IPv4 addresses of this device that others can reach, best guess first. */
	static TArray<FString> GetLocalAddresses();

private:
	void TickHost();
	void StartSweep(double Now);
	bool TickSearch(double Now);
	void SendQuery(uint32 HostOrderIp, int32 Port, double Now);

	struct FSeen
	{
		uint32 MatchId = 0;
		double LastHeard = 0.;
	};

	/** Two copies of the game on one PC cannot share a port, so hosts try a few and phones ask them all. */
	static constexpr int32 PortsToTry = 4;

	FSocket* HostSocket = nullptr;
	FSocket* SearchSocket = nullptr;

	int32 DiscoveryPort = 0;

	TArray<FToonGameListing> Listings;
	TArray<FSeen> Seen; // same order as Listings

	/** Addresses still to be asked in the current sweep. */
	TArray<uint32> SweepQueue;
	double NextBroadcast = 0.;
	double NextSweep = 0.;
	uint32 NextNonce = 1;
	TMap<uint32, double> SentAt;
};
