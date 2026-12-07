package com.tecnochat.app;

import android.app.Notification;
import android.app.NotificationChannel;
import android.app.NotificationManager;
import android.app.PendingIntent;
import android.app.Service;
import android.content.Intent;
import android.content.SharedPreferences;
import android.os.Build;
import android.os.IBinder;
import androidx.annotation.Nullable;
import java.util.List;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

public class ChatSyncService extends Service {
    public static final String PREFS = "tecno_chat_preferences";
    private static final String URL_KEY = "api_url";
    private static final String ACCESS_KEY = "access_key";
    private static final String LAST_ID = "last_sync_id";
    private static final String INITIALIZED = "sync_initialized";
    private static final String SERVICE_CHANNEL = "tecno_sync_service";
    private static final String MESSAGE_CHANNEL = "tecno_chat_messages";
    private static final int SERVICE_NOTIFICATION = 41;
    private ScheduledExecutorService scheduler;

    @Override public void onCreate() {
        super.onCreate();
        try {
            createChannels();
            startForeground(SERVICE_NOTIFICATION, serviceNotification());
        } catch (RuntimeException e) {
            // Se o fabricante bloquear o Foreground Service, não derruba o app.
            stopSelf();
            return;
        }
        scheduler = Executors.newSingleThreadScheduledExecutor();
        scheduler.scheduleWithFixedDelay(this::sync, 1, 5, TimeUnit.SECONDS);
    }
    @Override public int onStartCommand(Intent intent, int flags, int startId) { return START_STICKY; }
    private void sync() {
        try {
            SharedPreferences p = getSharedPreferences(PREFS, MODE_PRIVATE); String url = p.getString(URL_KEY, ""); String key = p.getString(ACCESS_KEY, ""); if (url.isEmpty() || key.isEmpty()) return;
            long last = p.getLong(LAST_ID, 0); List<Message> incoming = new ApiClient(url, key).fetchMessages(last); if (incoming.isEmpty()) return;
            boolean first = !p.getBoolean(INITIALIZED, false); long max = last;
            for (Message m : incoming) { if (m.id > max) max = m.id; if (!first && !m.isMine) notifyMessage(m); }
            p.edit().putLong(LAST_ID, max).putBoolean(INITIALIZED, true).apply();
        } catch (Exception ignored) { }
    }
    private void notifyMessage(Message m) {
        Intent open = new Intent(this, MainActivity.class); open.setFlags(Intent.FLAG_ACTIVITY_SINGLE_TOP | Intent.FLAG_ACTIVITY_CLEAR_TOP); PendingIntent pi = PendingIntent.getActivity(this, (int) m.id, open, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE);
        String title = m.senderName == null || m.senderName.isEmpty() ? "Nova mensagem" : m.senderName; String text = m.preview();
        Notification.Builder b = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(this, MESSAGE_CHANNEL) : new Notification.Builder(this); b.setSmallIcon(android.R.drawable.ic_dialog_email).setContentTitle(title).setContentText(text).setAutoCancel(true).setContentIntent(pi).setCategory(Notification.CATEGORY_MESSAGE).setPriority(Notification.PRIORITY_HIGH).setVibrate(new long[]{0, 250, 150, 250});
        ((NotificationManager) getSystemService(NOTIFICATION_SERVICE)).notify((int) (m.id % 1000000), b.build());
    }
    private Notification serviceNotification() { Intent open = new Intent(this, MainActivity.class); PendingIntent pi = PendingIntent.getActivity(this, 9, open, PendingIntent.FLAG_UPDATE_CURRENT | PendingIntent.FLAG_IMMUTABLE); Notification.Builder b = Build.VERSION.SDK_INT >= 26 ? new Notification.Builder(this, SERVICE_CHANNEL) : new Notification.Builder(this); return b.setSmallIcon(android.R.drawable.ic_popup_sync).setContentTitle("Tecno Chat ativo").setContentText("Sincronização em segundo plano").setOngoing(true).setShowWhen(false).setVisibility(Notification.VISIBILITY_SECRET).setContentIntent(pi).build(); }
    private void createChannels() { if (Build.VERSION.SDK_INT < 26) return; NotificationManager nm = getSystemService(NotificationManager.class); NotificationChannel service = new NotificationChannel(SERVICE_CHANNEL, "Sincronização", NotificationManager.IMPORTANCE_LOW); service.setDescription("Mantém a conexão com a API PHP"); nm.createNotificationChannel(service); NotificationChannel messages = new NotificationChannel(MESSAGE_CHANNEL, "Novas mensagens", NotificationManager.IMPORTANCE_HIGH); messages.setDescription("Avisos de mensagens recebidas do Telegram"); messages.enableVibration(true); messages.setVibrationPattern(new long[]{0,250,150,250}); messages.setSound(android.provider.Settings.System.DEFAULT_NOTIFICATION_URI, new android.media.AudioAttributes.Builder().setUsage(android.media.AudioAttributes.USAGE_NOTIFICATION).build()); nm.createNotificationChannel(messages); }
    @Override public void onDestroy() { if (scheduler != null) scheduler.shutdownNow(); super.onDestroy(); }
    @Nullable @Override public IBinder onBind(Intent intent) { return null; }
}
