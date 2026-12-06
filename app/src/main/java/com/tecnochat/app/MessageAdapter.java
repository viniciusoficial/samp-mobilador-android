package com.tecnochat.app;

import android.graphics.Color;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.view.Gravity;
import android.view.View;
import android.view.ViewGroup;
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
    private final int teal = Color.rgb(22, 78, 99);
    private final int ink = Color.rgb(18, 49, 61);
    private final int muted = Color.rgb(108, 129, 136);

    public MessageAdapter(Listener listener) { this.listener = listener; }
    public void replace(List<Message> value) { messages.clear(); messages.addAll(value); notifyDataSetChanged(); }
    public void append(List<Message> value) { int start = messages.size(); messages.addAll(value); notifyItemRangeInserted(start, value.size()); }
    public void remove(Message message) { int index = messages.indexOf(message); if (index >= 0) { messages.remove(index); notifyItemRemoved(index); } }
    public List<Message> getMessages() { return messages; }

    @NonNull @Override public Holder onCreateViewHolder(@NonNull ViewGroup parent, int viewType) { return new Holder(new LinearLayout(parent.getContext())); }
    @Override public void onBindViewHolder(@NonNull Holder holder, int position) { holder.bind(messages.get(position)); }
    @Override public int getItemCount() { return messages.size(); }

    class Holder extends RecyclerView.ViewHolder {
        final LinearLayout root;
        final TextView sender;
        final TextView body;
        final TextView attachment;
        final TextView reply;
        final TextView time;
        final TextView actions;
        Holder(View itemView) {
            super(itemView);
            root = (LinearLayout) itemView; root.setOrientation(LinearLayout.VERTICAL); root.setPadding(8, 6, 8, 6);
            sender = text(11, muted); body = text(15, ink); attachment = text(13, teal); reply = text(10, muted); time = text(10, muted); actions = text(10, muted);
        }
        void bind(Message message) {
            root.removeAllViews(); root.setGravity(message.isMine ? Gravity.END : Gravity.START);
            LinearLayout column = new LinearLayout(root.getContext()); column.setOrientation(LinearLayout.VERTICAL); column.setPadding(13, 10, 13, 8);
            GradientDrawable bubble = new GradientDrawable(); bubble.setCornerRadius(18); bubble.setColor(message.isMine ? teal : Color.WHITE); bubble.setStroke(1, message.isMine ? teal : Color.rgb(215,230,234)); column.setBackground(bubble);
            if (!message.isMine) { sender.setText(message.senderName); sender.setTypeface(Typeface.DEFAULT, Typeface.BOLD); column.addView(sender); }
            if (message.replyToPreview != null && !message.replyToPreview.isEmpty()) { reply.setText("↳ " + message.replyToPreview); reply.setPadding(0, 0, 0, 7); column.addView(reply); }
            if (!"text".equals(message.kind)) { attachment.setText(iconFor(message.kind) + "  " + (message.fileName == null ? "Abrir anexo" : message.fileName) + "\nToque para abrir"); attachment.setTextColor(message.isMine ? Color.WHITE : teal); attachment.setPadding(0, 3, 0, 7); attachment.setOnClickListener(v -> listener.onOpen(message)); column.addView(attachment); }
            if (message.body != null && !message.body.isEmpty()) { body.setText(message.body); body.setTextColor(message.isMine ? Color.WHITE : ink); column.addView(body); }
            time.setText(shortTime(message.createdAt) + (message.isMine ? "  ✓✓" : "")); time.setTextColor(message.isMine ? Color.rgb(190,225,232) : muted); time.setGravity(Gravity.END); column.addView(time);
            root.addView(column, new LinearLayout.LayoutParams(-2, -2));
            actions.setText("↩ Responder     🗑 Excluir"); actions.setPadding(4, 3, 4, 0); actions.setOnClickListener(v -> listener.onReply(message)); actions.setOnLongClickListener(v -> { listener.onDelete(message); return true; }); root.addView(actions);
        }
        private String iconFor(String kind) { if ("photo".equals(kind)) return "▧ FOTO"; if ("video".equals(kind)) return "▶ VÍDEO"; if ("audio".equals(kind)) return "◖ ÁUDIO"; return "▤ DOCUMENTO"; }
        private String shortTime(String value) { if (value == null) return ""; int t = value.indexOf('T'); if (t >= 0 && value.length() >= t + 6) return value.substring(t + 1, t + 6); return value; }
        private TextView text(int size, int color) { TextView view = new TextView(root.getContext()); view.setTextSize(size); view.setTextColor(color); return view; }
    }
}
