package com.tecnochat.app;

import android.content.ContentResolver;
import android.database.Cursor;
import android.net.Uri;
import android.provider.OpenableColumns;
import org.json.JSONArray;
import org.json.JSONObject;
import java.io.ByteArrayOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.net.HttpURLConnection;
import java.net.URL;
import java.net.URLEncoder;
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.UUID;

public class ApiClient {
    private final String baseUrl;
    private final String accessKey;
    private final String groupCode;
    public ApiClient(String baseUrl, String accessKey, String groupCode) { this.baseUrl = normalize(baseUrl); this.accessKey = accessKey.trim(); this.groupCode = groupCode == null ? "" : groupCode.trim(); }
    private static String normalize(String value) { String v = value.trim(); while (v.endsWith("/")) v = v.substring(0, v.length() - 1); return v; }
    public String baseUrl() { return baseUrl; }
    private HttpURLConnection open(String url, String method) throws IOException {
        HttpURLConnection c = (HttpURLConnection) new URL(url).openConnection();
        c.setRequestMethod(method); c.setConnectTimeout(12000); c.setReadTimeout(25000);
        c.setRequestProperty("Accept", "application/json"); c.setRequestProperty("X-API-Key", accessKey); if (!groupCode.isEmpty()) c.setRequestProperty("X-Group-Code", groupCode); c.setDoInput(true); return c;
    }
    private String read(HttpURLConnection c) throws IOException { InputStream in = c.getResponseCode() >= 400 ? c.getErrorStream() : c.getInputStream(); if (in == null) return ""; try (InputStream i = in; ByteArrayOutputStream out = new ByteArrayOutputStream()) { byte[] b = new byte[8192]; int n; while ((n = i.read(b)) != -1) out.write(b, 0, n); return out.toString(StandardCharsets.UTF_8.name()); } }
    private String checked(HttpURLConnection c) throws Exception { String text = read(c); int code = c.getResponseCode(); if (code < 200 || code >= 300) throw new Exception("HTTP " + code + ": " + (text.isEmpty() ? "erro na API" : text)); return text; }
    public List<Message> fetchMessages(long afterId) throws Exception {
        String url = baseUrl + "/mensagens.php?depois=" + URLEncoder.encode(String.valueOf(afterId), "UTF-8");
        HttpURLConnection c = open(url, "GET"); String text = checked(c); JSONArray a = new JSONArray(text); List<Message> list = new ArrayList<>();
        for (int i = 0; i < a.length(); i++) list.add(Message.fromJson(a.getJSONObject(i), baseUrl)); return list;
    }
    public Message sendText(String text, long replyToId) throws Exception {
        HttpURLConnection c = open(baseUrl + "/responder.php", "POST"); c.setDoOutput(true); c.setRequestProperty("Content-Type", "application/json; charset=UTF-8");
        JSONObject p = new JSONObject(); p.put("texto", text); if (replyToId > 0) p.put("responde_a", replyToId);
        try (OutputStream out = c.getOutputStream()) { out.write(p.toString().getBytes(StandardCharsets.UTF_8)); }
        String response = checked(c); JSONObject root = new JSONObject(response); JSONObject item = root.optJSONObject("mensagem"); if (item != null) return Message.fromJson(item, baseUrl); Message m = Message.fromJson(p, baseUrl); m.id = root.optLong("id", 0); m.telegramMessageId = m.id; m.senderName = "Técnico"; m.isMine = true; m.createdAt = "agora"; return m;
    }
    public Message sendFile(ContentResolver resolver, Uri uri, String text, long replyToId) throws Exception {
        String boundary = "----TecnoChat" + UUID.randomUUID(); HttpURLConnection c = open(baseUrl + "/responder.php", "POST"); c.setDoOutput(true); c.setRequestProperty("Content-Type", "multipart/form-data; boundary=" + boundary);
        String name = displayName(resolver, uri); String mime = resolver.getType(uri); if ("anexo".equals(name) && uri.getScheme() != null && uri.getScheme().equalsIgnoreCase("file")) name = new java.io.File(uri.getPath()).getName(); if (mime == null && name.toLowerCase().endsWith(".m4a")) mime = "audio/mp4"; if (mime == null) mime = "application/octet-stream";
        try (OutputStream out = c.getOutputStream(); InputStream in = resolver.openInputStream(uri)) { field(out, boundary, "texto", text == null ? "" : text); field(out, boundary, "responde_a", replyToId > 0 ? String.valueOf(replyToId) : ""); out.write(("--" + boundary + "\r\nContent-Disposition: form-data; name=\"arquivo\"; filename=\"" + name + "\"\r\nContent-Type: " + mime + "\r\n\r\n").getBytes(StandardCharsets.UTF_8)); if (in != null) { byte[] b = new byte[8192]; int n; while ((n = in.read(b)) != -1) out.write(b, 0, n); } out.write(("\r\n--" + boundary + "--\r\n").getBytes(StandardCharsets.UTF_8)); }
        String response = checked(c); JSONObject root = new JSONObject(response); JSONObject item = root.optJSONObject("mensagem"); if (item != null) return Message.fromJson(item, baseUrl); Message m = new Message(); m.id = root.optLong("id", 0); m.telegramMessageId = m.id; m.senderName = "Técnico"; m.fileName = name; m.kind = mime.startsWith("image/") ? "imagem" : mime.startsWith("video/") ? "video" : mime.startsWith("audio/") ? "audio" : "arquivo"; m.body = text == null ? "" : text; m.isMine = true; m.createdAt = "agora"; return m;
    }
    private void field(OutputStream out, String boundary, String name, String value) throws IOException { out.write(("--" + boundary + "\r\nContent-Disposition: form-data; name=\"" + name + "\"\r\n\r\n" + value + "\r\n").getBytes(StandardCharsets.UTF_8)); }
    public boolean health() throws Exception { fetchMessages(0); return true; }
    public boolean isGroupLocked() throws Exception {
        String url = baseUrl + "/grupos.php?codigo=" + URLEncoder.encode(groupCode, "UTF-8");
        HttpURLConnection c = open(url, "GET");
        JSONObject root = new JSONObject(checked(c));
        return root.optBoolean("bloqueado", false);
    }
    public static String displayName(ContentResolver r, Uri u) { String n = "anexo"; try (Cursor c = r.query(u, null, null, null, null)) { if (c != null && c.moveToFirst()) { int i = c.getColumnIndex(OpenableColumns.DISPLAY_NAME); if (i >= 0) n = c.getString(i); } } catch (Exception ignored) {} return n; }
}
