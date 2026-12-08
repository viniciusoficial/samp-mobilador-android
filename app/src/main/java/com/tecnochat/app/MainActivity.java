package com.tecnochat.app;

import android.Manifest;
import android.content.Context;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.pm.PackageManager;
import android.net.Uri;
import android.media.MediaRecorder;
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
import android.widget.Button;
import android.widget.ScrollView;
import android.widget.Toast;
import android.text.Editable;
import android.text.TextWatcher;
import java.io.File;
import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.core.view.WindowCompat;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;
import androidx.recyclerview.widget.ItemTouchHelper;
import java.util.Collections;
import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MainActivity extends AppCompatActivity implements MessageAdapter.Listener {
    private static final String PREFS="tecno_chat_preferences",GROUP_KEY="group_code",LAST_ID="last_sync_id",QUICK_KEY="quick_replies";
    private MessageAdapter adapter; private RecyclerView list; private TextView status,empty,replyName,replyText; private LinearLayout replyBar; private EditText input; private Message replyTo; private ApiClient api; private boolean locked; private MediaRecorder recorder; private File audioFile; private boolean recording; private final ExecutorService executor=Executors.newSingleThreadExecutor(); private ActivityResultLauncher<String[]> picker;
    @Override public void onCreate(Bundle state){super.onCreate(state);WindowCompat.setDecorFitsSystemWindows(getWindow(),true);getWindow().setStatusBarColor(getColor(R.color.chat_green));setContentView(R.layout.activity_main);immersive();picker=registerForActivityResult(new ActivityResultContracts.OpenDocument(),u->{if(u!=null)sendFile(u);});bind();requestNotificationPermission();configure();}
    private void immersive(){getWindow().setNavigationBarColor(getColor(R.color.chat_bg)); Window w=getWindow(); if(Build.VERSION.SDK_INT>=30){WindowInsetsController c=w.getInsetsController();if(c!=null){c.hide(WindowInsets.Type.navigationBars());c.setSystemBarsBehavior(WindowInsetsController.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE);}}else w.getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_HIDE_NAVIGATION|View.SYSTEM_UI_FLAG_IMMERSIVE_STICKY|View.SYSTEM_UI_FLAG_LAYOUT_HIDE_NAVIGATION|View.SYSTEM_UI_FLAG_LAYOUT_STABLE);}
    @Override public void onWindowFocusChanged(boolean has){super.onWindowFocusChanged(has);if(has)immersive();}
    private void bind(){
        list=findViewById(R.id.messages);list.setLayoutManager(new LinearLayoutManager(this));adapter=new MessageAdapter(this);list.setAdapter(adapter);new ItemTouchHelper(new ItemTouchHelper.SimpleCallback(0,ItemTouchHelper.RIGHT|ItemTouchHelper.LEFT){@Override public boolean onMove(RecyclerView r,RecyclerView.ViewHolder a,RecyclerView.ViewHolder b){return false;}@Override public float getSwipeThreshold(RecyclerView.ViewHolder h){return .22f;}@Override public void onSwiped(RecyclerView.ViewHolder h,int direction){int p=h.getAdapterPosition();if(p>=0&&p<adapter.getMessages().size()){onReply(adapter.getMessages().get(p));adapter.notifyItemChanged(p);}}}).attachToRecyclerView(list);status=findViewById(R.id.status);empty=findViewById(R.id.empty);input=findViewById(R.id.messageInput);replyBar=findViewById(R.id.replyBar);replyName=findViewById(R.id.replyName);replyText=findViewById(R.id.replyText);
        findViewById(R.id.settings).setOnClickListener(v->settings());findViewById(R.id.emoji).setOnClickListener(v->toggleEmojiPanel());findViewById(R.id.attach).setOnClickListener(v->picker.launch(new String[]{"*/*"}));findViewById(R.id.camera).setOnClickListener(v->picker.launch(new String[]{"image/*"}));findViewById(R.id.audio).setVisibility(View.GONE);findViewById(R.id.send).setOnTouchListener((v,e)->{if(locked)return true;boolean emptyText=input.getText().toString().trim().isEmpty();if(emptyText){if(e.getAction()==android.view.MotionEvent.ACTION_DOWN){startRecording();return true;}if(e.getAction()==android.view.MotionEvent.ACTION_UP||e.getAction()==android.view.MotionEvent.ACTION_CANCEL){stopRecordingAndSend();return true;}}else if(e.getAction()==android.view.MotionEvent.ACTION_UP){sendText();return true;}return true;});findViewById(R.id.cancelReply).setOnClickListener(v->clearReply());
        input.addTextChangedListener(new TextWatcher(){public void beforeTextChanged(CharSequence s,int st,int c,int a){}public void onTextChanged(CharSequence s,int st,int b,int c){if(!recording&&!locked)((TextView)findViewById(R.id.send)).setText(s.toString().trim().isEmpty()?"🎤":"➤");}public void afterTextChanged(Editable e){}});
        refreshQuickButtons();
    }
    private void quick(String text){
        input.setText(text);
        if (locked) { sendText(); return; }
        input.setSelection(input.length()); input.requestFocus();
        ((InputMethodManager)getSystemService(Context.INPUT_METHOD_SERVICE)).showSoftInput(input,InputMethodManager.SHOW_IMPLICIT);
    }
    private ArrayList<String> quickTexts(){
        String saved=getSharedPreferences(PREFS,MODE_PRIVATE).getString(QUICK_KEY,""); ArrayList<String> out=new ArrayList<>();
        if(!saved.isEmpty()) for(String s:saved.split("\\|",-1)) if(!s.trim().isEmpty()) out.add(s.trim());
        if(out.isEmpty()) Collections.addAll(out,"Reparo em andamento.","Reparo iniciado.","Reparo finalizado.","Concluído.","Não concluído.","Instalação iniciada !","Instalação finalizada.","Instalação em andamento.");
        return out;
    }
    private void saveQuickTexts(List<String> values){StringBuilder b=new StringBuilder();for(String value:values){String s=value.trim().replace("|"," ");if(!s.isEmpty()){if(b.length()>0)b.append('|');b.append(s);}}getSharedPreferences(PREFS,MODE_PRIVATE).edit().putString(QUICK_KEY,b.toString()).apply();refreshQuickButtons();}
    private void refreshQuickButtons(){LinearLayout container=findViewById(R.id.quickContainer);if(container==null)return;container.removeAllViews();for(String text:quickTexts()){Button b=new Button(this);b.setText(text);b.setTextAllCaps(false);b.setTextSize(14);b.setTextColor(getColor(R.color.text_primary));b.setMinWidth(0);b.setPadding(16,0,16,0);b.setBackgroundResource(R.drawable.bg_quick);b.setOnClickListener(v->quick(((Button)v).getText().toString()));LinearLayout.LayoutParams lp=new LinearLayout.LayoutParams(-2,38);lp.setMargins(0,0,5,0);container.addView(b,lp);}Button edit=new Button(this);edit.setId(R.id.quickEdit);edit.setText("✎ Editar");edit.setTextAllCaps(false);edit.setTextSize(14);edit.setTextColor(getColor(R.color.chat_green));edit.setMinWidth(0);edit.setBackgroundResource(R.drawable.bg_quick);edit.setOnClickListener(v->showQuickEditor());container.addView(edit,new LinearLayout.LayoutParams(-2,38));}
    private void showQuickEditor(){LinearLayout listBox=new LinearLayout(this);listBox.setOrientation(LinearLayout.VERTICAL);listBox.setPadding(24,0,24,0);for(String text:quickTexts())addQuickRow(listBox,text);Button add=new Button(this);add.setText("+ Adicionar resposta");add.setTextAllCaps(false);add.setOnClickListener(v->addQuickRow(listBox,""));listBox.addView(add);ScrollView scroll=new ScrollView(this);scroll.addView(listBox);new AlertDialog.Builder(this).setTitle("Respostas rápidas").setMessage("Edite, exclua ou adicione frases para aparecerem na barra do chat.").setView(scroll).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(d,w)->{ArrayList<String> values=new ArrayList<>();for(int i=0;i<listBox.getChildCount()-1;i++){View row=listBox.getChildAt(i);EditText field=(EditText)row.findViewWithTag("quick_text");if(field!=null&&!field.getText().toString().trim().isEmpty())values.add(field.getText().toString().trim());}saveQuickTexts(values);}).show();}
    private void addQuickRow(LinearLayout parent,String text){LinearLayout row=new LinearLayout(this);row.setGravity(android.view.Gravity.CENTER_VERTICAL);EditText field=new EditText(this);field.setTag("quick_text");field.setSingleLine(true);field.setText(text);field.setHint("Texto da resposta");row.addView(field,new LinearLayout.LayoutParams(0,55,1));Button remove=new Button(this);remove.setText("Excluir");remove.setTextAllCaps(false);remove.setOnClickListener(v->parent.removeView(row));row.addView(remove,new LinearLayout.LayoutParams(-2,50));parent.addView(row,parent.getChildCount()>0?parent.getChildCount()-1:0);}
    private void toggleEmojiPanel(){
        LinearLayout content=findViewById(R.id.emojiContent); View panel=findViewById(R.id.emojiPanel);
        if(panel.getVisibility()==View.VISIBLE){panel.setVisibility(View.GONE);return;}
        if(content.getChildCount()==0){String[] emojis={"😀","😂","😍","😊","😉","👍","👎","🙏","👏","✅","❌","❤️","🔥","🎉","😄","😢","😡","🤔","🚗","⏳","📍","📷","🎤","📄"};for(String emoji:emojis){TextView b=new TextView(this);b.setText(emoji);b.setTextSize(25);b.setGravity(android.view.Gravity.CENTER);b.setPadding(8,0,8,0);b.setOnClickListener(v->{int start=input.getSelectionStart();if(start<0)start=input.length();input.getText().insert(start,((TextView)v).getText());input.requestFocus();});content.addView(b);}}
        panel.setVisibility(View.VISIBLE);
    }
    private void requestNotificationPermission(){if(Build.VERSION.SDK_INT>=33&&checkSelfPermission(Manifest.permission.POST_NOTIFICATIONS)!=PackageManager.PERMISSION_GRANTED)requestPermissions(new String[]{Manifest.permission.POST_NOTIFICATIONS},7);}
    private void startRecording(){if(Build.VERSION.SDK_INT>=23&&checkSelfPermission(Manifest.permission.RECORD_AUDIO)!=PackageManager.PERMISSION_GRANTED){requestPermissions(new String[]{Manifest.permission.RECORD_AUDIO},8);Toast.makeText(this,"Permita o microfone e toque novamente",Toast.LENGTH_SHORT).show();return;}try{audioFile=new File(getCacheDir(),"audio_"+System.currentTimeMillis()+".m4a");recorder=new MediaRecorder();recorder.setAudioSource(MediaRecorder.AudioSource.MIC);recorder.setOutputFormat(MediaRecorder.OutputFormat.MPEG_4);recorder.setAudioEncoder(MediaRecorder.AudioEncoder.AAC);recorder.setOutputFile(audioFile.getAbsolutePath());recorder.prepare();recorder.start();recording=true;((TextView)findViewById(R.id.send)).setText("●");status.setText("gravando áudio — solte para enviar");}catch(Exception e){recording=false;Toast.makeText(this,"Não foi possível gravar áudio",Toast.LENGTH_SHORT).show();}}
    private void stopRecordingAndSend(){if(!recording)return;try{recorder.stop();recorder.release();recorder=null;recording=false;((TextView)findViewById(R.id.send)).setText("🎤");status.setText(locked?"bloqueado":"online");if(audioFile!=null&&audioFile.exists())sendFile(Uri.fromFile(audioFile));}catch(Exception e){if(recorder!=null){try{recorder.release();}catch(Exception ignored){}}recording=false;((TextView)findViewById(R.id.send)).setText("🎤");Toast.makeText(this,"Áudio muito curto ou inválido",Toast.LENGTH_SHORT).show();}}
    private void configure(){SharedPreferences p=getSharedPreferences(PREFS,MODE_PRIVATE);String g=p.getString(GROUP_KEY,"");if(!g.isEmpty()){api=new ApiClient(AppConfig.API_URL,AppConfig.API_KEY,g);startSyncService();sync(false);}else status.setText("configure o grupo");}
    private void startSyncService(){
        Intent i=new Intent(this,ChatSyncService.class);
        try {
            if(Build.VERSION.SDK_INT>=26) startForegroundService(i); else startService(i);
        } catch (RuntimeException ignored) {
            // Alguns fabricantes bloqueiam o início do serviço em segundo plano.
            // O chat continua funcionando enquanto a Activity estiver aberta.
        }
    }
    private void sync(boolean incremental){if(api==null)return;long after=incremental&&!adapter.getMessages().isEmpty()?adapter.getMessages().get(adapter.getItemCount()-1).id:0;executor.execute(()->{try{List<Message> got=api.fetchMessages(after);boolean estado=api.isGroupLocked();runOnUiThread(()->{if(after==0)adapter.replace(got);else if(!got.isEmpty())adapter.append(got);empty.setVisibility(adapter.getItemCount()==0?View.VISIBLE:View.GONE);applyLock(estado);status.setText(estado?"bloqueado":"online");if(!got.isEmpty())list.scrollToPosition(adapter.getItemCount()-1);});}catch(Exception e){runOnUiThread(()->status.setText("sem conexão"));}});}
    private void applyLock(boolean value){locked=value;input.setEnabled(!value);input.setFocusable(!value);input.setFocusableInTouchMode(!value);findViewById(R.id.send).setEnabled(!value);findViewById(R.id.emoji).setEnabled(!value);findViewById(R.id.attach).setEnabled(!value);findViewById(R.id.camera).setEnabled(!value);findViewById(R.id.audio).setEnabled(!value);if(value){findViewById(R.id.emojiPanel).setVisibility(View.GONE);input.clearFocus();((InputMethodManager)getSystemService(Context.INPUT_METHOD_SERVICE)).hideSoftInputFromWindow(input.getWindowToken(),0);}}
    @Override protected void onResume(){super.onResume();immersive();if(api!=null)sync(true);}
    private void sendText(){String text=input.getText().toString().trim();if(text.isEmpty())return;if(api==null){settings();return;}long reply=replyTo==null?0:replyTo.id;Message selectedReply=replyTo;input.setEnabled(false);executor.execute(()->{try{Message m=api.sendText(text,reply);runOnUiThread(()->{if(selectedReply!=null&&(m.replyToPreview==null||m.replyToPreview.isEmpty())){m.replyToId=selectedReply.id;m.replyToPreview=selectedReply.preview();}adapter.append(Collections.singletonList(m));empty.setVisibility(View.GONE);input.setText("");input.setEnabled(true);clearReply();list.scrollToPosition(adapter.getItemCount()-1);});}catch(Exception e){runOnUiThread(()->{input.setEnabled(true);Toast.makeText(this,e.getMessage(),Toast.LENGTH_LONG).show();});}});}
    private void sendFile(Uri uri){if(api==null){settings();return;}long reply=replyTo==null?0:replyTo.id;Message selectedReply=replyTo;input.setEnabled(false);executor.execute(()->{try{Message m=api.sendFile(getContentResolver(),uri,input.getText().toString(),reply);runOnUiThread(()->{if(selectedReply!=null&&(m.replyToPreview==null||m.replyToPreview.isEmpty())){m.replyToId=selectedReply.id;m.replyToPreview=selectedReply.preview();}adapter.append(Collections.singletonList(m));empty.setVisibility(View.GONE);input.setText("");input.setEnabled(true);clearReply();list.scrollToPosition(adapter.getItemCount()-1);});}catch(Exception e){runOnUiThread(()->{input.setEnabled(true);Toast.makeText(this,e.getMessage(),Toast.LENGTH_LONG).show();});}});}
    private void settings(){EditText group=new EditText(this);group.setHint("Digite o código do grupo");group.setSingleLine(true);group.setText(getSharedPreferences(PREFS,MODE_PRIVATE).getString(GROUP_KEY,""));LinearLayout box=new LinearLayout(this);box.setOrientation(LinearLayout.VERTICAL);box.setPadding(32,0,32,0);box.addView(group);new AlertDialog.Builder(this).setTitle("Código do grupo").setMessage("Digite aqui o código criado no site de grupos. Exemplo: cliente-centro").setView(box).setNegativeButton("Cancelar",null).setPositiveButton("Salvar",(d,w)->{String code=group.getText().toString().trim();getSharedPreferences(PREFS,MODE_PRIVATE).edit().putString(GROUP_KEY,code).putBoolean("sync_initialized",false).putLong(LAST_ID,0).apply();api=new ApiClient(AppConfig.API_URL,AppConfig.API_KEY,code);startSyncService();sync(false);}).show();}
    @Override public void onReply(Message m){replyTo=m;replyName.setText(m.senderName);replyText.setText(m.preview());replyBar.setVisibility(View.VISIBLE);input.requestFocus();((InputMethodManager)getSystemService(Context.INPUT_METHOD_SERVICE)).showSoftInput(input,InputMethodManager.SHOW_IMPLICIT);}
    private void clearReply(){replyTo=null;replyBar.setVisibility(View.GONE);}
    @Override public void onDelete(Message m){adapter.remove(m);}
    @Override public void onOpen(Message m){if(m.fileUrl==null||m.fileUrl.isEmpty()){Toast.makeText(this,"Arquivo não disponível",Toast.LENGTH_SHORT).show();return;}try{startActivity(new Intent(Intent.ACTION_VIEW,Uri.parse(m.fileUrl)));}catch(Exception e){Toast.makeText(this,"Não há aplicativo para abrir este arquivo",Toast.LENGTH_SHORT).show();}}
    @Override protected void onDestroy(){executor.shutdownNow();super.onDestroy();}
}
