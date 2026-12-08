package com.tecnochat.app;

/** Configuração fixa distribuída dentro do APK. Altere antes de compilar. */
public final class AppConfig {
    private AppConfig() {}

    // Sem barra no final. Exemplo: https://seu-dominio.com/chat-api
    public static final String API_URL = "https://SEU-DOMINIO.COM/chat-api";

    // Deve ser exatamente igual a API_KEY do config.php.
    public static final String API_KEY = "COLE_AQUI_A_MESMA_API_KEY_DO_PHP";
}
