package com.tecnochat.app;

/** Configuração fixa distribuída dentro do APK. Altere antes de compilar. */
public final class AppConfig {
    private AppConfig() {}

    // Sem barra no final. Exemplo: https://seu-dominio.com/chat-api
    public static final String API_URL = "https://tools.digitalns.com.br/services/chat/viaapp";

    // Deve ser exatamente igual a API_KEY do config.php.
    public static final String API_KEY = "1234";
}
