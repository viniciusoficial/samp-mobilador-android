package com.sampmobile.launcher.utils;

import java.util.Locale;

/**
 * Runtime bridge for legacy Chinese literals in code paths that cannot reasonably receive a Context
 * (download engines, mod importers, diagnostics and other non-UI utility layers).
 * Declarative XML layouts still use normal Android string resources.
 *
 * Language resolution for runtime literals:
 *   1) PT-BR  -> I18nPtBr table, then the English table (never Chinese)
 *   2) EN     -> I18nZhEn table
 *   3) ZH     -> the original literal
 *
 * The Chinese literal stays the stable lookup key, so code that builds messages keeps working
 * unchanged and English can be added later for any new PT-BR entry.
 */
public final class I18n {
    private static volatile String language = LocaleManager.LANG_PT;

    private I18n() {}

    public static void setLanguage(String language) {
        String normalized = LocaleManager.normalize(language);
        if (LocaleManager.LANG_AUTO.equals(normalized)) {
            normalized = LocaleManager.LANG_PT;
        }
        I18n.language = normalized;
    }

    public static String currentLanguage() {
        return language;
    }

    public static boolean isEnglish() {
        return LocaleManager.LANG_EN.equals(language);
    }

    public static boolean isPortuguese() {
        return LocaleManager.LANG_PT.equals(language);
    }

    public static String tr(String zh) {
        if (zh == null) return null;
        if (LocaleManager.LANG_PT.equals(language)) {
            String pt = I18nPtBr.lookup(zh);
            if (pt != null) return pt;
            String en = I18nZhEn.lookup(zh);
            return en != null ? en : zh;
        }
        if (LocaleManager.LANG_EN.equals(language)) {
            String translated = I18nZhEn.lookup(zh);
            return translated != null ? translated : zh;
        }
        return zh;
    }

    public static String trf(String zhFormat, Object... args) {
        return String.format(Locale.US, tr(zhFormat), args);
    }
}
