package com.revolution.shinobi;

import android.app.Activity;
import android.util.Log;
import android.widget.Toast;

import okhttp3.OkHttpClient;
import okhttp3.Request;
import okhttp3.Response;
import okhttp3.WebSocket;
import okhttp3.WebSocketListener;

// Connection test for the relay in tools/relay. The C++ side is not wired up yet.
final class NetBridge {
	private static final String TAG = "NetBridge";

	static void test(final Activity activity, String url) {
		final OkHttpClient client = new OkHttpClient();
		client.newWebSocket(new Request.Builder().url(url).build(), new WebSocketListener() {
			@Override
			public void onMessage(WebSocket socket, String text) {
				show(activity, "relay: " + text);
				socket.close(1000, null);
			}

			@Override
			public void onFailure(WebSocket socket, Throwable error, Response response) {
				show(activity, "relay failed: " + error);
			}
		});
	}

	private static void show(final Activity activity, final String message) {
		Log.i(TAG, message);
		activity.runOnUiThread(new Runnable() {
			@Override
			public void run() {
				Toast.makeText(activity, message, Toast.LENGTH_LONG).show();
			}
		});
	}
}
