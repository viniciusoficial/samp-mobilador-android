package com.tecnochat.app;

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
    private final List<Message> messages = new ArrayList<>();
    private final Listener listener;
    public MessageAdapter(Listener listener) { this.listener = listener; }
    public void replace(List<Message> value) { messages.clear(); messages.addAll(value); notifyDataSetChanged(); }
    public void append(List<Message> value) { int start = messages.size(); messages.addAll(value); notifyItemRangeInserted(start, value.size()); }
    public void remove(Message message) { int i = messages.indexOf(message); if (i >= 0) { messages.remove(i); notifyItemRemoved(i); } }
    public List<Message> getMessages() { return messages; }
    @NonNull @Override public Holder onCreateViewHolder(@NonNull ViewGroup p, int v) { return new Holder(LayoutInflater.from(p.getContext()).inflate(com.tecnochat.app.R.layout.item_message, p, false)); }
    @Override public void onBindViewHolder(@NonNull Holder h, int position) { h.bind(messages.get(position)); }
    @Override public int getItemCount() { return messages.size(); }
    class Holder extends RecyclerView.ViewHolder {
        LinearLayout bubble; TextView sender, time, referenced, body, attachment; Button reply;
        Holder(View v) { super(v); bubble=v.findViewById(R.id.bubble); sender=v.findViewById(R.id.sender); time=v.findViewById(R.id.time); referenced=v.findViewById(R.id.referenced); body=v.findViewById(R.id.body); attachment=v.findViewById(R.id.attachment); reply=v.findViewById(R.id.reply); }
        void bind(Message m) {
            sender.setText(m.senderName); time.setText(shortTime(m.createdAt)); body.setText(m.body == null ? "" : m.body); body.setVisibility(m.body == null || m.body.isEmpty() ? View.GONE : View.VISIBLE);
            if (m.replyToPreview != null && !m.replyToPreview.isEmpty()) { referenced.setText("↳ " + m.replyToPreview); referenced.setVisibility(View.VISIBLE); } else referenced.setVisibility(View.GONE);
            if (m.fileName != null && !m.fileName.isEmpty()) { attachment.setText(icon(m.kind) + "  " + m.fileName + "\nToque para abrir"); attachment.setVisibility(View.VISIBLE); attachment.setOnClickListener(v -> listener.onOpen(m)); } else attachment.setVisibility(View.GONE);
            reply.setVisibility(m.isMine ? View.GONE : View.VISIBLE); reply.setOnClickListener(v -> listener.onReply(m));
            bubble.setBackgroundResource(m.isMine ? R.drawable.bg_outgoing : R.drawable.bg_incoming);
        }
        private String icon(String k) { if ("foto".equalsIgnoreCase(k) || "photo".equalsIgnoreCase(k)) return "▧ FOTO"; if ("video".equalsIgnoreCase(k)) return "▶ VÍDEO"; if ("audio".equalsIgnoreCase(k)) return "◖ ÁUDIO"; return "▤ ARQUIVO"; }
        private String shortTime(String value) { if (value == null) return ""; int t=value.indexOf('T'); if (t >= 0 && value.length() >= t+6) return value.substring(t+1,t+6); return value; }
    }
}
