package com.tecnochat.app;

import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
import android.widget.ImageView;
import android.graphics.BitmapFactory;
import android.media.MediaPlayer;
import java.io.InputStream;
import java.net.URL;
import androidx.annotation.NonNull;
import androidx.recyclerview.widget.RecyclerView;
import java.util.ArrayList;
import java.util.List;

public class MessageAdapter extends RecyclerView.Adapter<MessageAdapter.Holder> {
    public interface Listener { void onReply(Message message); void onDelete(Message message); void onOpen(Message message); }
    private final List<Message> messages = new ArrayList<>(); private final Listener listener;
    public MessageAdapter(Listener listener) { this.listener = listener; }
    public void replace(List<Message> value) { messages.clear(); messages.addAll(value); notifyDataSetChanged(); }
    public void append(List<Message> value) { int start=messages.size(); messages.addAll(value); notifyItemRangeInserted(start,value.size()); }
    public void remove(Message message) { int i=messages.indexOf(message); if(i>=0){messages.remove(i);notifyItemRemoved(i);} }
    public List<Message> getMessages(){return messages;}
    @NonNull @Override public Holder onCreateViewHolder(@NonNull ViewGroup p,int v){return new Holder(LayoutInflater.from(p.getContext()).inflate(R.layout.item_message,p,false));}
    @Override public void onBindViewHolder(@NonNull Holder h,int pos){h.bind(messages.get(pos));}
    @Override public int getItemCount(){return messages.size();}
    class Holder extends RecyclerView.ViewHolder {
        LinearLayout row,bubble; TextView sender,referenced,body,attachment,time,reply; ImageView image; Button audio; MediaPlayer player;
        Holder(View v){super(v);row=v.findViewById(R.id.row);bubble=v.findViewById(R.id.bubble);sender=v.findViewById(R.id.sender);referenced=v.findViewById(R.id.referenced);body=v.findViewById(R.id.body);attachment=v.findViewById(R.id.attachment);image=v.findViewById(R.id.attachmentImage);audio=v.findViewById(R.id.playAudio);time=v.findViewById(R.id.time);reply=v.findViewById(R.id.reply);}
        void bind(Message m){
            row.setGravity(m.isMine?Gravity.END:Gravity.START); bubble.setBackgroundResource(m.isMine?R.drawable.bg_outgoing:R.drawable.bg_incoming);
            sender.setText(m.senderName); sender.setVisibility(m.isMine?View.GONE:View.VISIBLE);
            body.setText(m.body==null?"":m.body); body.setVisibility(m.body==null||m.body.isEmpty()?View.GONE:View.VISIBLE);
            if(m.replyToPreview!=null&&!m.replyToPreview.isEmpty()){referenced.setText("↪ Respondendo a: "+m.replyToPreview);referenced.setVisibility(View.VISIBLE);}else referenced.setVisibility(View.GONE);
            boolean hasAttachment=m.fileName!=null&&!m.fileName.isEmpty()&&m.fileUrl!=null&&!m.fileUrl.isEmpty();
            image.setVisibility(View.GONE); audio.setVisibility(View.GONE); attachment.setVisibility(View.GONE);
            if(hasAttachment && ("imagem".equalsIgnoreCase(m.kind)||"photo".equalsIgnoreCase(m.kind))){
                image.setVisibility(View.VISIBLE); image.setImageResource(android.R.drawable.ic_menu_gallery); new Thread(()->{try(InputStream in=new URL(m.fileUrl).openStream()){final android.graphics.Bitmap b=BitmapFactory.decodeStream(in);image.post(()->{if(b!=null)image.setImageBitmap(b);});}catch(Exception ignored){}}).start(); image.setOnClickListener(v->listener.onOpen(m));
            } else if(hasAttachment && ("audio".equalsIgnoreCase(m.kind)||"voice".equalsIgnoreCase(m.kind))){
                audio.setVisibility(View.VISIBLE); audio.setText("▶  Reproduzir áudio"); audio.setOnClickListener(v->{try{if(player!=null&&player.isPlaying()){player.pause();audio.setText("▶  Continuar áudio");return;}if(player==null){player=new MediaPlayer();player.setDataSource(m.fileUrl);player.setOnPreparedListener(p->{p.start();audio.setText("⏸  Pausar áudio");});player.setOnCompletionListener(p->audio.setText("▶  Reproduzir áudio"));player.prepareAsync();}else{player.start();audio.setText("⏸  Pausar áudio");}}catch(Exception e){audio.setText("Não foi possível reproduzir");}});
            } else if(hasAttachment){attachment.setText(icon(m.kind)+"  "+m.fileName+"\nToque para abrir");attachment.setVisibility(View.VISIBLE);attachment.setOnClickListener(v->listener.onOpen(m));}else{attachment.setText("");attachment.setOnClickListener(null);}
            time.setText(formatTime(m.createdAt)); reply.setVisibility(View.VISIBLE); reply.setOnClickListener(v->listener.onReply(m)); bubble.setOnLongClickListener(v->{listener.onReply(m);return true;}); bubble.setAlpha(0f);bubble.animate().alpha(1f).setDuration(180).start();
        }
        private String icon(String k){if("imagem".equalsIgnoreCase(k)||"photo".equalsIgnoreCase(k))return "📷 Foto";if("video".equalsIgnoreCase(k))return "🎥 Vídeo";if("audio".equalsIgnoreCase(k))return "🎤 Áudio";if("pdf".equalsIgnoreCase(k))return "📄 PDF";return "📎 Arquivo";}
        private String formatTime(String v){try{long n=Long.parseLong(v);if(n<100000000000L)n*=1000;return new java.text.SimpleDateFormat("dd/MM HH:mm",java.util.Locale.getDefault()).format(new java.util.Date(n));}catch(Exception ignored){}if(v==null)return "";int t=v.indexOf('T');if(t>=0&&v.length()>=t+6)return v.substring(0,t+6).replace('T',' ');return v;}
    }
}
