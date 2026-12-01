package com.sampmobile.launcher.utils;

import java.util.HashMap;
import java.util.Map;

/**
 * PT-BR runtime messages. Keys are the original Chinese literals (stable identifiers), exactly
 * like {@link I18nZhEn}, so a message can be translated without touching the calling code.
 *
 * Only entries that are NOT covered by I18nZhEn are required for a Chinese-free PT-BR build,
 * because I18n falls back to the English table. Entries covered by both tables use PT first.
 */
final class I18nPtBr {
    private static final Map<String, String> PT = new HashMap<>();

    static {
        // Startup / game process
        PT.put("SAMP 已启动", "SAMP iniciado");
        PT.put("游戏数据存储目录不可用", "Diretório de dados do jogo indisponível");

        // Update / installer flow
        PT.put("\n\n更新内容：\n", "\n\nNovidades:\n");
        PT.put("\n\n覆盖安装将完整保留您的游戏数据包、模组与个人设置。",
                "\n\nA atualização por cima mantém seus pacotes de dados, mods e configurações.");
        PT.put("\n安装包大小：%s", "\nTamanho do pacote: %s");
        PT.put("前往下载", "Ir para o download");
        PT.put("去授权", "Autorizar");
        PT.put("发现新版本", "Nova versão disponível");
        PT.put("发现重要更新", "Atualização importante disponível");
        PT.put("安装包 SHA-256 校验不通过，已自动删除残包，请重试",
                "A verificação SHA-256 do pacote falhou; o arquivo parcial foi removido, tente novamente");
        PT.put("当前已是最新版本 (v%s)", "Você já está na versão mais recente (v%s)");
        PT.put("当前版本：v%s\n最新版本：v%s", "Versão atual: v%s\nVersão mais recente: v%s");
        PT.put("忽略此版本", "Ignorar esta versão");
        PT.put("无法保存下载完成的安装包", "Não foi possível salvar o pacote baixado");
        PT.put("无法打开浏览器", "Não foi possível abrir o navegador");
        PT.put("无法调起系统安装器，请尝试使用浏览器下载安装",
                "Não foi possível abrir o instalador do sistema; tente baixar pelo navegador");
        PT.put("暂未检测到更新服务（open-mp.cn 尚未上线或网络异常）",
                "Serviço de atualização indisponível (open-mp.cn fora do ar ou falha de rede)");
        PT.put("更新包已下载完成。请在系统设置中允许本应用安装未知来源应用，返回后点击「立即安装」即可原地覆盖更新。",
                "Pacote baixado. Permita instalar apps de fontes desconhecidas nas configurações do sistema, "
                        + "volte e toque em “Instalar agora” para atualizar por cima.");
        PT.put("更新包已就绪", "Pacote de atualização pronto");
        PT.put("正在下载 v%s", "Baixando v%s");
        PT.put("正在下载更新包...", "Baixando o pacote de atualização...");
        PT.put("正在下载更新包（节点 %d/%d）...", "Baixando o pacote (servidor %d/%d)...");
        PT.put("正在下载更新包，请稍候...", "Baixando o pacote de atualização, aguarde...");
        PT.put("正在校验安装包完整性 (SHA-256)...", "Verificando a integridade do pacote (SHA-256)...");
        PT.put("正在检查更新，请稍候...", "Verificando atualizações, aguarde...");
        PT.put("正在连接更新服务器...", "Conectando ao servidor de atualização...");
        PT.put("浏览器下载", "Baixar pelo navegador");
        PT.put("版本 v%s 已下载并校验通过，授权完成后点击下方按钮立即安装。",
                "A versão v%s foi baixada e verificada. Conclua a autorização e toque no botão abaixo para instalar.");
        PT.put("版本: v%s (%s) | 设备: %s %s | 系统: Android %s (SDK %d) | 页大小: %dKB | 剩余空间: %d MB\n",
                "Versão: v%s (%s) | Dispositivo: %s %s | Sistema: Android %s (SDK %d) | "
                        + "Página: %dKB | Espaço livre: %d MB\n");
        PT.put("立即安装", "Instalar agora");
        PT.put("立即更新", "Atualizar agora");
        PT.put("需要允许安装应用", "É preciso permitir a instalação de apps");

        // Diagnostics / crash report headers
        PT.put("\n--- 上次异常终止会话的异常摘要 (", "\n--- Resumo da exceção da sessão encerrada de forma anormal (");
        PT.put("\n--- 上次异常终止会话的运行记录末尾 (", "\n--- Final do registro da sessão encerrada de forma anormal (");
        PT.put("--- 原生崩溃报告 (", "--- Relatório de falha nativa (");
        PT.put("--- 最近异常退出的系统 Trace 摘要 (pid=", "--- Resumo do trace do sistema da última saída anormal (pid=");
        PT.put("--- 系统进程退出记录 (ApplicationExitInfo) ---\n",
                "--- Registros de saída de processo do sistema (ApplicationExitInfo) ---\n");
        PT.put("（该日志文件无内容：客户端进程在写出首条日志前即终止，死亡点位于 native 初始化极早期）\n",
                "(log vazio: o processo do cliente terminou antes de gravar a primeira linha, "
                        + "falha na fase inicial do native)\n");
    }

    private I18nPtBr() {}

    static String lookup(String zh) {
        return PT.get(zh);
    }
}
