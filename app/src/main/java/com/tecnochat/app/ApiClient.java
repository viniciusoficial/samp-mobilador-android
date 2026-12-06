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
import java.nio.charset.StandardCharsets;
import java.util.ArrayList;
import java.util.List;
import java.util.UUID;

public class ApiClient {
    private final String baseUrl;
    private final String accessKey;

    public ApiClient(String baseUrl, String accessKey) {
        this.baseUrl = baseUrl.trim().replaceAll("/$", "");
        this.accessKey = accessKey.trim();
    }

    private String endpoint(String action) {
        String api = (baseUrl.endsWith("/api") || baseUrl.toLowerCase().endsWith(".php"))
                ? baseUrl : baseUrl + "/api.php";
        return api + "?action=" + action;
    }

    private HttpURLConnection open(String url, String method) throws IOException {
        HttpURLConnection connection = (HttpURLConnection) new URL(url).openConnection();
        connection.setRequestMethod(method);
        connection.setConnectTimeout(15000);
        connection.setReadTimeout(45000);
        connection.setRequestProperty("Accept", "application/json");
        connection.setRequestProperty("X-Tecno-Key", accessKey);
        connection.setDoInput(true);
        return connection;
    }

    private String readBody(HttpURLConnection connection) throws IOException {
        InputStream input = connection.getResponseCode() >= 400 ? connection.getErrorStream() : connection.getInputStream();
        if (input == null) return "";
        try (InputStream stream = input; ByteArrayOutputStream output = new ByteArrayOutputStream()) {
            byte[] buffer = new byte[8192];
            int read;
            while ((read = stream.read(buffer)) != -1) output.write(buffer, 0, read);
            return output.toString(StandardCharsets.UTF_8.name());
        }
    }

    private JSONObject checked(HttpURLConnection connection) throws Exception {
        String body = readBody(connection);
        JSONObject json = body.isEmpty() ? new JSONObject() : new JSONObject(body);
        if (connection.getResponseCode() < 200 || connection.getResponseCode() >= 300) {
            throw new Exception(json.optString("error", "Erro HTTP " + connection.getResponseCode()));
        }
        return json;
    }

    public List<Message> fetchMessages(long afterId) throws Exception {
        HttpURLConnection connection = open(endpoint("messages") + "&limit=100&after_id=" + afterId, "GET");
        JSONObject json = checked(connection);
        JSONArray array = json.optJSONArray("messages");
        List<Message> result = new ArrayList<>();
        if (array != null) for (int i = 0; i < array.length(); i++) result.add(Message.fromJson(array.getJSONObject(i)));
        return result;
    }

    public Message sendText(String text, long replyToId) throws Exception {
        HttpURLConnection connection = open(endpoint("send"), "POST");
        connection.setDoOutput(true);
        connection.setRequestProperty("Content-Type", "application/json; charset=UTF-8");
        JSONObject payload = new JSONObject();
        payload.put("text", text);
        if (replyToId > 0) payload.put("reply_to_id", replyToId);
        try (OutputStream output = connection.getOutputStream()) {
            output.write(payload.toString().getBytes(StandardCharsets.UTF_8));
        }
        return Message.fromJson(checked(connection).getJSONObject("message"));
    }

    public Message sendFile(ContentResolver resolver, Uri uri, String text, long replyToId) throws Exception {
        String boundary = "----TecnoChat" + UUID.randomUUID();
        HttpURLConnection connection = open(endpoint("send"), "POST");
        connection.setDoOutput(true);
        connection.setRequestProperty("Content-Type", "multipart/form-data; boundary=" + boundary);
        String name = displayName(resolver, uri);
        String mime = resolver.getType(uri);
        if (mime == null) mime = "application/octet-stream";
        try (OutputStream output = connection.getOutputStream(); InputStream input = resolver.openInputStream(uri)) {
            writeField(output, boundary, "text", text == null ? "" : text);
            writeField(output, boundary, "reply_to_id", replyToId > 0 ? String.valueOf(replyToId) : "");
            output.write(("--" + boundary + "\r\n").getBytes(StandardCharsets.UTF_8));
            output.write(("Content-Disposition: form-data; name=\"attachment\"; filename=\"" + name + "\"\r\n").getBytes(StandardCharsets.UTF_8));
            output.write(("Content-Type: " + mime + "\r\n\r\n").getBytes(StandardCharsets.UTF_8));
            if (input != null) {
                byte[] buffer = new byte[8192]; int read;
                while ((read = input.read(buffer)) != -1) output.write(buffer, 0, read);
            }
            output.write(("\r\n--" + boundary + "--\r\n").getBytes(StandardCharsets.UTF_8));
        }
        return Message.fromJson(checked(connection).getJSONObject("message"));
    }

    private void writeField(OutputStream output, String boundary, String name, String value) throws IOException {
        output.write(("--" + boundary + "\r\n").getBytes(StandardCharsets.UTF_8));
        output.write(("Content-Disposition: form-data; name=\"" + name + "\"\r\n\r\n").getBytes(StandardCharsets.UTF_8));
        output.write((value + "\r\n").getBytes(StandardCharsets.UTF_8));
    }

    public void deleteMessage(long telegramMessageId) throws Exception {
        HttpURLConnection connection = open(endpoint("delete") + "&id=" + telegramMessageId, "DELETE");
        checked(connection);
    }

    public boolean health() throws Exception {
        HttpURLConnection connection = open(endpoint("health"), "GET");
        checked(connection);
        return true;
    }

    public static String displayName(ContentResolver resolver, Uri uri) {
        String result = "anexo";
        try (Cursor cursor = resolver.query(uri, null, null, null, null)) {
            if (cursor != null && cursor.moveToFirst()) {
                int index = cursor.getColumnIndex(OpenableColumns.DISPLAY_NAME);
                if (index >= 0) result = cursor.getString(index);
            }
        } catch (Exception ignored) { }
        return result;
    }
}
