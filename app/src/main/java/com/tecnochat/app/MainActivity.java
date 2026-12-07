package com.tecnochat.app;

import android.Manifest;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.os.Build;
import android.os.Bundle;
import android.view.View;
import android.view.Window;
import android.view.WindowInsets;
import android.view.WindowInsetsController;
import android.view.inputmethod.InputMethodManager;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.Toast;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import java.util.Collections;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MainActivity extends AppCompatActivity implements MessageAdapter.Listener {
    private static final String PREFS="tecno_chat_preferences",URL_KEY="api_url",ACCESS_KEY="access_key",LAST_ID="last_sync_id";
    private MessageAdapter adapter; private RecyclerView list; private TextView status,empty,replyName,replyText; private LinearLayout replyBar; private EditText input; private Message replyTo; private ApiClient api; private final ExecutorService executor=Executors.newSingleThreadExecutor(); private ActivityResultLauncher<String[]> picker;
    @Override public void onCreate(Bundle state){super.onCreate(state);getWindow().setStatusBarColor(getColor(R.color.chat_green));setContentView(R.layout.activity_main);immersive();picker=registerForActivityResult(new ActivityResultContracts.OpenDocument(),u->{if(u!=null)sendFile(u);});bind();requestNotificationPermission();configure();}
    private void immersive(){getWindow().setNavigationBarColor(getColor(R.color.chat_bg)); Window w=getWindow(); if(Build.VERSION.SDK_INT>=30){WindowInsetsController c=w.getInsetsController();if(c!=null){c.hide(WindowInsets.Type.navigationBars());c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);}}else w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_HIDE_NAVIGATION|View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY|View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION|View.SYSTEM_UI_FLAG_LAYOUT_STABLE);}
    @Override public void onWindowFocusChanged(boolean has){super.onWindowFocusChanged(has);if(has)immersive();}
    private void bind(){
        list=findViewById(R.id.messages);list.setLayoutManager(new LinearLayoutManager(this));adapter=new MessageAdapter(this);list.setAdapter(adapter);status=findViewById(R.id.status);empty=findViewById(R.id.empty);input=findViewById(R.id.messageInput);replyBar=findViewById(R.id.replyBar);replyName=findViewById(R.id.replyName);replyText=findViewById(R.id.replyText);
        findViewById(R.id.settings).setOnClickListener(v->settings());findViewById(R.id.attach).setOnClickListener(v->picker.launch(new String[]{"*/*"}));findViewById(R.id.camera).setOnClickListener(v->picker.launch(new String[]{"image/*"}));findViewById(R.id.send).setOnClickListener(v->sendText());findViewById(R.id.cancelReply).setOnClickListener(v->clearReply());
        findViewById(R.id.quickPath).setOnClickListener(v->quick("🚗 A caminho"));findViewById(R.id.quickProgress).setOnClickListener(v->quick("⏳ Em andamento"));findViewById(R.id.quickFail).setOnClickListener(v->quick("❌ Não consegui"));findViewById(R.id.quickOk).setOnClickListener(v->quick("👍 Ok, entendi"));
    }
    private void quick(String text){input.setText(text);input.setSelection(input.length());input.requestFocus();((InputMethodManager)getSystemService(Context.INPUT_METHOD_SERVICE)).showSoftInput(input,InputMethodManager.SHOW_IMPLICIT);}
    private void requestNotificationPermission(){if(Build.VERSION.SDK_INT>=33&&checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED)requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},7);}
    private void configure(){SharedPreferences p=getSharedPreferences(PREFS,MODE_PRIVATE);String u=p.getString(URL_KEY,"");String k=p.getString(ACCESS_KEY,"");if(!u.isEmpty()&&!k.isEmpty()){api=new ApiClient(u,k);startSyncService();sync(false);}else status.setText("offline");}
    private void startSyncService(){
        Intent i=new Intent(this,ChatSyncService.class);
        try {
            if(Build.VERSION.SDK_INT>=26) startForegroundService(i); else startService(i);
        } catch (RuntimeException ignored) {
            // Alguns fabricantes bloqueiam o início do serviço em segundo plano.
            // O chat continua funcionando enquanto a Activity estiver aberta.
        }
    }
    private void sync(boolean incremental){if(api==null)return;long after=incremental&&!adapter.getMessages().isEmpty()?adapter.getMessages().get(adapter.getItemCount()-1).id:0;executor.execute(()->{try{List<Message> got=api.fetchMessages(after);runOnUiThread(()->{if(after==0)adapter.replace(got);else if(!got.isEmpty())adapter.append(got);empty.setVisibility(adapter.getItemCount()==0?View.VISIBLE:View.GONE);status.setText("online");if(!got.isEmpty())list.scrollToPosition(adapter.getItemCount()-1);});}catch(Exception e){runOnUiThread(()->status.setText("sem conexão"));}});}
    @Override protected void onResume(){super.onResume();immersive();if(api!=null)sync(true);}
    private void sendText(){String text=input.getText().toString().trim();if(text.isEmpty())return;if(api==null){settings();return;}long reply=replyTo==null?0:replyTo.id;input.setEnabled(false);executor.execute(()->{try{Message m=api.sendText(text,reply);runOnUiThread(()->{adapter.append(Collections.singletonList(m));empty.setVisibility(View.GONE);input.setText("");input.setEnabled(true);clearReply();list.scrollToPosition(adapter.getItemCount()-1);});}catch(Exception e){runOnUiThread(()->{input.setEnabled(true);Toast.makeText(this,e.getMessage(),Toast.LENGTH_LONG).show();});}});}
    private void sendFile(Uri uri){if(api==null){settings();return;}long reply=replyTo==null?0:replyTo.id;input.setEnabled(false);executor.execute(()->{try{Message m=api.sendFile(getContentResolver(),uri,input.getText().toString(),reply);runOnUiThread(()->{adapter.append(Collections.singletonList(m));empty.setVisibility(View.GONE);input.setText("");input.setEnabled(true);clearReply();list.scrollToPosition(adapter.getItemCount()-1);});}catch(Exception e){runOnUiThread(()->{input.setEnabled(true);Toast.makeText(this,e.getMessage(),Toast.LENGTH_LONG).show();});}});}
    private void settings(){EditText url=new EditText(this);url.setHint("https://dominio.com/chat-api");url.setSingleLine(true);url.setText(getSharedPreferences(PREFS,MODE_PRIVATE).getString(URL_KEY,""));EditText key=new EditText(this);key.setHint("API_KEY");key.setSingleLine(true);key.setInputType(0x81);key.setText(getSharedPreferences(PREFS,MODE_PRIVATE).getString(ACCESS_KEY,""));LinearLayout box=new LinearLayout(this);box.setOrientation(LinearLayout.VERTICAL);box.setPadding(32,0,32,0);box.addView(url);box.addView(key);new AlertDialog.Builder(this).setTitle("Configurar API PHP").setView(box).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(d,w)->{getSharedPreferences(PREFS,MODE_PRIVATE).edit().putString(URL_KEY,url.getText().toString().trim()).putString(ACCESS_KEY,key.getText().toString().trim()).putBoolean("sync_initialized",false).putLong(LAST_ID,0).apply();api=new ApiClient(url.getText().toString(),key.getText().toString());startSyncService();sync(false);}).show();}
    @Override public void onReply(Message m){replyTo=m;replyName.setText(m.senderName);replyText.setText(m.preview());replyBar.setVisibility(View.VISIBLE);input.requestFocus();((InputMethodManager)getSystemService(Context.INPUT_METHOD_SERVICE)).showSoftInput(input,InputMethodManager.SHOW_IMPLICIT);}
    private void clearReply(){replyTo=null;replyBar.setVisibility(View.GONE);}
    @Override public void onDelete(Message m){adapter.remove(m);}
    @Override public void onOpen(Message m){if(m.fileUrl==null||m.fileUrl.isEmpty()){Toast.makeText(this,"Arquivo não disponível",Toast.LENGTH_SHORT).show();return;}try{startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(m.fileUrl)));}catch(Exception e){Toast.makeText(this,"Não há aplicativo para abrir este arquivo",Toast.LENGTH_SHORT).show();}}
    @Override protected void onDestroy(){executor.shutdownNow();super.onDestroy();}
}
