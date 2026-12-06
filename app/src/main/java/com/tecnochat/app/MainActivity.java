package com.tecnochat.app;

import android.content.Intent;
import android.content.SharedPreferences;
import android.graphics.Color;
import android.net.Uri;
import android.os.Bundle;
import android.provider.Settings;
import android.view.Gravity;
import android.view.View;
import android.view.inputmethod.InputMethodManager;
import android.content.Context;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import androidx.activity.result.ActivityResultLauncher;
import androidx.activity.result.contract.ActivityResultContracts;
import androidx.appcompat.app.AlertDialog;
import androidx.appcompat.app.AppCompatActivity;
import androidx.recyclerview.widget.LinearLayoutManager;
import androidx.recyclerview.widget.RecyclerView;

import java.util.ArrayList;
import java.util.List;
import java.util.concurrent.ExecutorService;
import java.util.concurrent.Executors;

public class MainActivity extends AppCompatActivity implements MessageAdapter.Listener {
    private static final String PREFS = "tecno_chat_preferences";
    private static final String URL_KEY = "api_url";
    private static final String ACCESS_KEY = "access_key";
    private final int teal = Color.rgb(22, 78, 99);
    private final int ink = Color.rgb(18, 49, 61);
    private final int muted = Color.rgb(108, 129, 136);
    private final int bg = Color.rgb(246, 250, 250);

    private MessageAdapter adapter;
    private RecyclerView recycler;
    private TextView status;
    private EditText composer;
    private Message replyTo;
    private ApiClient api;
    private final ExecutorService executor = Executors.newSingleThreadExecutor();
    private ActivityResultLauncher<String[]> filePicker;

    @Override public void onCreate(Bundle state) {
        super.onCreate(state);
        getWindow().setStatusBarColor(bg); getWindow().getDecorView().setSystemUiVisibility(View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR);
        filePicker = registerForActivityResult(new ActivityResultContracts.OpenDocument(), uri -> { if (uri != null) sendAttachment(uri); });
        buildScreen();
        configureFromPreferences();
    }

    private void buildScreen() {
        LinearLayout root = new LinearLayout(this); root.setOrientation(LinearLayout.VERTICAL); root.setBackgroundColor(bg);
        LinearLayout header = row(18, 12, 18, 8); header.setGravity(Gravity.CENTER_VERTICAL);
        TextView mark = label("T", 22, Color.WHITE); mark.setGravity(Gravity.CENTER); mark.setBackground(round(teal, 15)); header.addView(mark, box(44, 44));
        LinearLayout titles = new LinearLayout(this); titles.setOrientation(LinearLayout.VERTICAL); titles.setPadding(11, 0, 0, 0); header.addView(titles, weight(1));
        TextView eyebrow = label("CENTRAL DE CAMPO", 9, Color.rgb(42,163,154)); eyebrow.setTypeface(null, 1); titles.addView(eyebrow);
        TextView title = label("Tecno Chat", 23, ink); title.setTypeface(null, 1); titles.addView(title);
        Button settings = button("⚙", 20, Color.WHITE, Color.TRANSPARENT); settings.setTextColor(teal); settings.setOnClickListener(v -> showSettings()); header.addView(settings, box(48, 44));
        root.addView(header);
        status = label("Modo demonstração", 11, muted); status.setPadding(12, 7, 12, 7); status.setBackground(round(Color.rgb(232,247,247), 10)); LinearLayout.LayoutParams statusParams = new LinearLayout.LayoutParams(-1, -2); statusParams.setMargins(18, 0, 18, 7); root.addView(status, statusParams);

        recycler = new RecyclerView(this); recycler.setLayoutManager(new LinearLayoutManager(this)); recycler.setBackgroundColor(bg); adapter = new MessageAdapter(this); recycler.setAdapter(adapter); root.addView(recycler, new LinearLayout.LayoutParams(-1, 0, 1));
        LinearLayout composerRow = row(10, 8, 10, 8); composerRow.setBackgroundColor(Color.WHITE);
        Button attach = button("+", 24, teal, Color.rgb(231,243,245)); attach.setOnClickListener(v -> filePicker.launch(new String[]{"*/*"})); composerRow.addView(attach, box(44, 44));
        composer = new EditText(this); composer.setHint("Escreva uma resposta..."); composer.setTextSize(14); composer.setTextColor(ink); composer.setHintTextColor(Color.rgb(145,162,168)); composer.setSingleLine(false); composer.setMaxLines(4); composer.setPadding(12, 4, 8, 4); composerRow.addView(composer, weight(1));
        Button send = button("↑", 22, Color.WHITE, teal); send.setOnClickListener(v -> sendText()); composerRow.addView(send, box(44, 44)); root.addView(composerRow);
        TextView helper = label("+ para enviar foto, vídeo ou documento", 10, Color.rgb(145,162,168)); helper.setGravity(Gravity.CENTER); root.addView(helper, new LinearLayout.LayoutParams(-1, 26));
        setContentView(root);
    }

    private void configureFromPreferences() {
        SharedPreferences prefs = getSharedPreferences(PREFS, MODE_PRIVATE); String url = prefs.getString(URL_KEY, ""); String key = prefs.getString(ACCESS_KEY, "");
        if (!url.isEmpty() && !key.isEmpty()) { api = new ApiClient(url, key); status.setText("Conectando ao Telegram..."); sync(false); }
        else status.setText("Modo demonstração · configure a API no ⚙");
    }

    private void sync(boolean incremental) {
        if (api == null) return;
        long after = incremental && !adapter.getMessages().isEmpty() ? adapter.getMessages().get(adapter.getItemCount() - 1).id : 0;
        executor.execute(() -> { try { List<Message> result = api.fetchMessages(after); runOnUiThread(() -> { if (after == 0) adapter.replace(result); else adapter.append(result); status.setText("Sincronizado com Telegram · atualização automática"); if (!result.isEmpty()) recycler.scrollToPosition(adapter.getItemCount() - 1); }); } catch (Exception error) { runOnUiThread(() -> status.setText("API: " + error.getMessage())); } });
    }

    private void sendText() {
        String text = composer.getText().toString().trim(); if (text.isEmpty()) return;
        if (api == null) { Toast.makeText(this, "Configure a URL e a chave da API primeiro.", Toast.LENGTH_SHORT).show(); showSettings(); return; }
        final long replyId = replyTo == null ? 0 : replyTo.telegramMessageId; composer.setEnabled(false);
        executor.execute(() -> { try { Message sent = api.sendText(text, replyId); runOnUiThread(() -> { adapter.append(java.util.Collections.singletonList(sent)); composer.setText(""); composer.setEnabled(true); replyTo = null; recycler.scrollToPosition(adapter.getItemCount() - 1); }); } catch (Exception error) { runOnUiThread(() -> { composer.setEnabled(true); Toast.makeText(this, error.getMessage(), Toast.LENGTH_LONG).show(); }); } });
    }

    private void sendAttachment(Uri uri) {
        if (api == null) { Toast.makeText(this, "Configure a URL e a chave da API primeiro.", Toast.LENGTH_SHORT).show(); showSettings(); return; }
        final long replyId = replyTo == null ? 0 : replyTo.telegramMessageId; composer.setEnabled(false);
        executor.execute(() -> { try { Message sent = api.sendFile(getContentResolver(), uri, "", replyId); runOnUiThread(() -> { adapter.append(java.util.Collections.singletonList(sent)); composer.setEnabled(true); replyTo = null; recycler.scrollToPosition(adapter.getItemCount() - 1); }); } catch (Exception error) { runOnUiThread(() -> { composer.setEnabled(true); Toast.makeText(this, error.getMessage(), Toast.LENGTH_LONG).show(); }); } });
    }

    private void showSettings() {
        LinearLayout form = new LinearLayout(this); form.setOrientation(LinearLayout.VERTICAL); form.setPadding(8, 4, 8, 0);
        EditText url = new EditText(this); url.setHint("https://seu-dominio.com/tecno-api/api"); url.setText(getSharedPreferences(PREFS, MODE_PRIVATE).getString(URL_KEY, "")); url.setSingleLine(true); form.addView(url, new LinearLayout.LayoutParams(-1, 55));
        EditText key = new EditText(this); key.setHint("Chave de acesso"); key.setText(getSharedPreferences(PREFS, MODE_PRIVATE).getString(ACCESS_KEY, "")); key.setSingleLine(true); key.setInputType(0x00000081); form.addView(key, new LinearLayout.LayoutParams(-1, 55));
        TextView note = label("Sem login: estes dados ficam somente neste aparelho.\nPython usa /api; PHP usa /api.php.", 11, muted); note.setPadding(0, 10, 0, 4); form.addView(note);
        AlertDialog dialog = new AlertDialog.Builder(this).setTitle("Conectar ao grupo").setView(form).setNegativeButton("Cancelar", null).setNeutralButton("Testar", null).setPositiveButton("Salvar", null).create();
        dialog.setOnShowListener(ignored -> { dialog.getButton(AlertDialog.BUTTON_NEUTRAL).setOnClickListener(v -> testConnection(url.getText().toString(), key.getText().toString())); dialog.getButton(AlertDialog.BUTTON_POSITIVE).setOnClickListener(v -> { saveSettings(url.getText().toString(), key.getText().toString()); dialog.dismiss(); }); }); dialog.show();
    }

    private void saveSettings(String url, String key) { getSharedPreferences(PREFS, MODE_PRIVATE).edit().putString(URL_KEY, url.trim()).putString(ACCESS_KEY, key.trim()).apply(); api = new ApiClient(url, key); status.setText("Conectando ao Telegram..."); sync(false); }
    private void testConnection(String url, String key) { executor.execute(() -> { try { new ApiClient(url, key).health(); runOnUiThread(() -> Toast.makeText(this, "API respondeu corretamente.", Toast.LENGTH_SHORT).show()); } catch (Exception error) { runOnUiThread(() -> Toast.makeText(this, error.getMessage(), Toast.LENGTH_LONG).show()); } }); }

    @Override public void onReply(Message message) { replyTo = message; composer.setHint("Respondendo a: " + message.preview()); composer.requestFocus(); ((InputMethodManager)getSystemService(INPUT_METHOD_SERVICE)).showSoftInput(composer, InputMethodManager.SHOW_IMPLICIT); }
    @Override public void onDelete(Message message) { new AlertDialog.Builder(this).setTitle("Excluir mensagem?").setMessage("O app removerá localmente e tentará remover do grupo.").setNegativeButton("Cancelar", null).setPositiveButton("Excluir", (d, w) -> { adapter.remove(message); if (api != null) executor.execute(() -> { try { api.deleteMessage(message.telegramMessageId); } catch (Exception error) { runOnUiThread(() -> Toast.makeText(this, error.getMessage(), Toast.LENGTH_LONG).show()); } }); }).show(); }
    @Override public void onOpen(Message message) { if (message.fileUrl == null || message.fileUrl.isEmpty()) { Toast.makeText(this, "Arquivo ainda não disponível.", Toast.LENGTH_SHORT).show(); return; } try { startActivity(new Intent(Intent.ACTION_VIEW, Uri.parse(message.fileUrl))); } catch (Exception error) { Toast.makeText(this, "Não há aplicativo para abrir este arquivo.", Toast.LENGTH_SHORT).show(); } }

    private TextView label(String text, int size, int color) { TextView view = new TextView(this); view.setText(text); view.setTextSize(size); view.setTextColor(color); return view; }
    private Button button(String text, int size, int color, int background) { Button button = new Button(this); button.setText(text); button.setTextSize(size); button.setTextColor(color); button.setAllCaps(false); button.setPadding(0, 0, 0, 0); button.setBackground(round(background, 14)); return button; }
    private LinearLayout row(int left, int top, int right, int bottom) { LinearLayout row = new LinearLayout(this); row.setOrientation(LinearLayout.HORIZONTAL); row.setPadding(left, top, right, bottom); return row; }
    private LinearLayout.LayoutParams box(int width, int height) { return new LinearLayout.LayoutParams(width, height); }
    private LinearLayout.LayoutParams weight(float value) { return new LinearLayout.LayoutParams(0, -1, value); }
    private android.graphics.drawable.Drawable round(int color, float radius) { android.graphics.drawable.GradientDrawable drawable = new android.graphics.drawable.GradientDrawable(); drawable.setColor(color); drawable.setCornerRadius(radius); return drawable; }

    @Override protected void onDestroy() { executor.shutdownNow(); super.onDestroy(); }
}
