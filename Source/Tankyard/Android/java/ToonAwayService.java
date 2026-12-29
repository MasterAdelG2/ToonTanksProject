// Runs only while the player of a match with other people is in another app, for two minutes at most.
// Without it, Android freezes the game a few seconds after switching, and the connection to the others breaks.

package com.epicgames.unreal;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Context;
import android.content.Intent;
import android.content.pm.ServiceInfo;
import android.os.Build;
import android.os.Handler;
import android.os.IBinder;
import android.os.Looper;
import android.os.PowerManager;
import android.util.Log;

public class ToonAwayService extends Service
{
	private static final String TAG = "ToonAway";
	private static final String CHANNEL = "toon_away";
	private static final int NOTIFICATION = 7177;
	private static final String SECONDS = "seconds";

	private final Handler Timer = new Handler(Looper.getMainLooper());
	private PowerManager.WakeLock Awake;

	/** Never throws: without this service the match only gets lost sooner. */
	public static void begin(Context context, int seconds)
	{
		try
		{
			Intent intent = new Intent(context, ToonAwayService.class).putExtra(SECONDS, seconds);
			if (Build.VERSION.SDK_INT >= 26)
			{
				context.startForegroundService(intent);
			}
			else
			{
				context.startService(intent);
			}
		}
		catch (Exception e)
		{
			Log.w(TAG, "could not start: " + e);
		}
	}

	public static void end(Context context)
	{
		try
		{
			context.stopService(new Intent(context, ToonAwayService.class));
		}
		catch (Exception e)
		{
			Log.w(TAG, "could not stop: " + e);
		}
	}

	@Override
	public int onStartCommand(Intent intent, int flags, int startId)
	{
		final int seconds = intent != null ? intent.getIntExtra(SECONDS, 120) : 120;
		try
		{
			if (Build.VERSION.SDK_INT >= 34)
			{
				startForeground(NOTIFICATION, makeNotification(), ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE);
			}
			else
			{
				startForeground(NOTIFICATION, makeNotification());
			}
		}
		catch (Exception e)
		{
			Log.w(TAG, "not allowed: " + e);
			stopSelf();
			return START_NOT_STICKY;
		}

		// The connection also has to answer while the screen is off.
		if (Awake == null)
		{
			PowerManager power = (PowerManager)getSystemService(Context.POWER_SERVICE);
			Awake = power.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "Tankyard:away");
			Awake.setReferenceCounted(false);
		}
		Awake.acquire(seconds * 1000L);
		Timer.removeCallbacksAndMessages(null);
		Timer.postDelayed(new Runnable() { @Override public void run() { stopSelf(); } }, seconds * 1000L);
		Log.i(TAG, "keeping the match for " + seconds + " s");
		return START_NOT_STICKY;
	}

	private Notification makeNotification()
	{
		Notification.Builder builder;
		if (Build.VERSION.SDK_INT >= 26)
		{
			NotificationManager manager = (NotificationManager)getSystemService(Context.NOTIFICATION_SERVICE);
			manager.createNotificationChannel(new NotificationChannel(CHANNEL, "Running match", NotificationManager.IMPORTANCE_LOW));
			builder = new Notification.Builder(this, CHANNEL);
		}
		else
		{
			builder = new Notification.Builder(this);
		}
		Intent open = getPackageManager().getLaunchIntentForPackage(getPackageName());
		if (open != null)
		{
			builder.setContentIntent(PendingIntent.getActivity(this, 0, open, PendingIntent.FLAG_IMMUTABLE | PendingIntent.FLAG_UPDATE_CURRENT));
		}
		return builder
			.setSmallIcon(getApplicationInfo().icon)
			.setContentTitle("Your match is waiting")
			.setContentText("Come back within two minutes.")
			.setOngoing(true)
			.build();
	}

	@Override
	public void onDestroy()
	{
		Timer.removeCallbacksAndMessages(null);
		if (Awake != null && Awake.isHeld())
		{
			Awake.release();
		}
		Log.i(TAG, "done");
		super.onDestroy();
	}

	/** The player swiped the game away. */
	@Override
	public void onTaskRemoved(Intent intent)
	{
		stopSelf();
	}

	@Override
	public IBinder onBind(Intent intent)
	{
		return null;
	}
}
