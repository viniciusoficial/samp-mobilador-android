package com.tecnochat.app;

import org.json.JSONObject;

public class Message {
    public long id;
    public long telegramMessageId;
    public String senderName = "Telegram";
    public String body = "";
    public String kind = "text";
    public String fileName = "";
    public String fileUrl = "";
    public String createdAt = "";
    public long replyToId;
    public String replyToPreview = "";
    public boolean isMine;

    public static Message fromJson(JSONObject json, String baseUrl) {
        Message m = new Message();
        m.id = json.optLong("id", json.optLong("tg_id", 0));
        m.telegramMessageId = json.optLong("tg_id", m.id);
        m.senderName = json.optString("de", json.optString("senderName", "Telegram"));
        m.body = json.optString("texto", json.optString("body", ""));
        m.kind = json.optString("tipo", json.optString("kind", "text"));
        m.fileName = json.isNull("nome") ? json.optString("fileName", "") : json.optString("nome", "");
        if ("null".equalsIgnoreCase(m.fileName)) m.fileName = "";
        m.createdAt = json.optString("hora", json.optString("createdAt", ""));
        m.replyToId = json.optLong("responde_a_tg", json.optLong("replyToId", 0));
        m.replyToPreview = json.optString("responde_a_preview", json.optString("replyToPreview", ""));
        String file = json.isNull("arquivo") ? "" : json.optString("arquivo", "");
        if ("null".equalsIgnoreCase(file)) file = "";
        if (!file.isEmpty()) m.fileUrl = baseUrl.replaceAll("/$", "") + "/uploads/" + file;
        String direction = json.optString("direcao", "");
        m.isMine = "tecnico".equalsIgnoreCase(direction) || "saida".equalsIgnoreCase(direction) || "enviada".equalsIgnoreCase(direction) || json.optBoolean("isMine", false);
        return m;
    }

    public String preview() {
        if (fileName != null && !fileName.isEmpty()) {
            String tipo = kindLabel();
            if (body != null && !body.isEmpty()) return tipo + ": " + body;
            return tipo + ": " + fileName;
        }
        if (body != null && !body.isEmpty()) return body;
        return "Anexo";
    }

    public String kindLabel() {
        if ("imagem".equalsIgnoreCase(kind) || "photo".equalsIgnoreCase(kind)) return "Foto";
        if ("video".equalsIgnoreCase(kind)) return "Vídeo";
        if ("audio".equalsIgnoreCase(kind) || "voice".equalsIgnoreCase(kind)) return "Áudio";
        if ("pdf".equalsIgnoreCase(kind)) return "PDF";
        if (fileName != null && !fileName.isEmpty()) return "Arquivo";
        return "Mensagem";
    }
}
