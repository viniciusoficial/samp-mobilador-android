package com.tecnochat.app;

import android.view.Gravity;
import android.view.LayoutInflater;
import android.view.View;
import android.view.ViewGroup;
import android.widget.Button;
import android.widget.LinearLayout;
import android.widget.TextView;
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
        LinearLayout row,bubble; TextView sender,referenced,body,attachment,time,reply;
        Holder(View v){super(v);row=v.findViewById(R.id.row);bubble=v.findViewById(R.id.bubble);sender=v.findViewById(R.id.sender);referenced=v.findViewById(R.id.referenced);body=v.findViewById(R.id.body);attachment=v.findViewById(R.id.attachment);time=v.findViewById(R.id.time);reply=v.findViewById(R.id.reply);}
        void bind(Message m){
            row.setGravity(m.isMine?Gravity.END:Gravity.START); bubble.setBackgroundResource(m.isMine?R.drawable.bg_outgoing:R.drawable.bg_incoming);
            sender.setText(m.senderName); sender.setVisibility(m.isMine?View.GONE:View.VISIBLE);
            body.setText(m.body==null?"":m.body); body.setVisibility(m.body==null||m.body.isEmpty()?View.GONE:View.VISIBLE);
            if(m.replyToPreview!=null&&!m.replyToPreview.isEmpty()){referenced.setText("↳ "+m.replyToPreview);referenced.setVisibility(View.VISIBLE);}else referenced.setVisibility(View.GONE);
            boolean hasAttachment=m.fileName!=null&&!m.fileName.isEmpty()&&m.fileUrl!=null&&!m.fileUrl.isEmpty();
            if(hasAttachment){attachment.setText(icon(m.kind)+"  "+m.fileName+"\nToque para abrir");attachment.setVisibility(View.VISIBLE);attachment.setOnClickListener(v->listener.onOpen(m));}else{attachment.setText("");attachment.setVisibility(View.GONE);attachment.setOnClickListener(null);}
            time.setText(shortTime(m.createdAt)); reply.setVisibility(m.isMine?View.GONE:View.VISIBLE); reply.setOnClickListener(v->listener.onReply(m));
        }
        private String icon(String k){if("imagem".equalsIgnoreCase(k)||"photo".equalsIgnoreCase(k))return "📷 Foto";if("video".equalsIgnoreCase(k))return "🎥 Vídeo";if("audio".equalsIgnoreCase(k))return "🎤 Áudio";if("pdf".equalsIgnoreCase(k))return "📄 PDF";return "📎 Arquivo";}
        private String shortTime(String v){if(v==null)return "";int t=v.indexOf('T');if(t>=0&&v.length()>=t+6)return v.substring(t+1,t+6);if(v.length()>=5&&v.charAt(2)==':')return v.substring(0,5);return v;}
    }
}
