package com.tecnochat.app;

import org.json.JSONObject;

public class Message {
    public long id;
    public long telegramMessageId;
    public String senderName = "Telegram";
    public String senderInitials = "?";
    public String body = "";
    public String kind = "text";
    public String fileName;
    public String fileUrl;
    public String createdAt = "";
    public long replyToId;
    public String replyToPreview;
    public boolean isMine;

    public static Message fromJson(JSONObject json) {
        Message message = new Message();
        message.id = json.optLong("id");
        message.telegramMessageId = json.optLong("telegramMessageId");
        message.senderName = json.optString("senderName", "Telegram");
        message.senderInitials = json.optString("senderInitials", "?");
        message.body = json.optString("body", "");
        message.kind = json.optString("kind", "text");
        message.fileName = json.optString("fileName", null);
        message.fileUrl = json.optString("fileUrl", null);
        message.createdAt = json.optString("createdAt", "");
        message.replyToId = json.optLong("replyToId", 0);
        message.replyToPreview = json.optString("replyToPreview", null);
        message.isMine = json.optBoolean("isMine", false);
        return message;
    }

    public String preview() {
        if (body != null && !body.isEmpty()) return body;
        if (fileName != null && !fileName.isEmpty()) return fileName;
        return "Anexo";
    }
}
