// Desktop input menu (SA-MP PC style) drawn with the existing ImGui renderer.
//
// Interaction model:
//   * Mouse / touchpad cursor  -> hover + click / drag sliders
//   * Keyboard                 -> Up/Down (or W/S), Left/Right, Enter, Esc/Tab
//   * Gamepad                  -> D-pad / left stick, A (accept), B (back)
//
// Every value written here belongs to InputPc::Config and is persisted on close in
// SAMP/input_pc.json (versioned, clamped, tolerant of old/hand-edited files).

#include "../InputPc.h"

#include "ImGuiRenderer.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace InputPc {

namespace {

enum class RowKind : uint8_t {
	Bool = 0,
	Float,
	MenuKey,
	Info,
	Action,
	Preset,
};

struct Row {
	const char* label = "";
	RowKind kind = RowKind::Info;
	bool* boolValue = nullptr;
	float* floatValue = nullptr;
	float minValue = 0.0f;
	float maxValue = 1.0f;
	float step = 0.05f;
	std::string valueText;
	const char* hint = "";
	int actionId = 0;
};

struct MenuUiState {
	int page = 0;
	int selection = 0;
	bool dragging = false;
	int dragRow = -1;
	float dragStartCursorX = 0.0f;
	float dragStartValue = 0.0f;
	float dragWidth = 1.0f;
	bool dirty = false;
};

MenuUiState g_ui;

constexpr int kPageCount = 3;

const char* const kPageTitles[kPageCount] = {
	"Teclado e Mouse",
	"Controle",
	"Diagnostico",
};

// Indexed by input_pc::Action (see InputPcCore.h); every slot exists so the diagnostics panel
// can report any pressed bit without out-of-bounds reads.
const char* const kActionNames[] = {
	"TAB (Action)",                       // Action
	"C (Crouch / Buzina)",                // Crouch
	"Botao esquerdo (Atirar)",            // Fire
	"Espaco (Correr / Freio de mao)",     // Sprint
	"F / Enter (Entrar / Interagir)",     // SecondaryAttack
	"Shift (Pular / Freio de mao)",       // Jump
	"E (Proxima arma / Olhar direita)",   // LookRight
	"Botao direito (Mira)",               // Handbrake
	"Q (Arma anterior / Olhar esquerda)", // LookLeft
	"2 (Gear / Num)",                     // Submission
	"Alt (Andar devagar)",                // Walk
	"W (Frente)",                         // AnalogUp
	"S (Tras)",                           // AnalogDown
	"A (Esquerda)",                       // AnalogLeft
	"D (Direita)",                        // AnalogRight
	"Y (Sim no dialogo)",                 // Yes
	"N (Nao no dialogo)",                 // No
	"H (Ctrl-back)",                      // CtrlBack
};
static_assert(sizeof(kActionNames) / sizeof(kActionNames[0]) == input_pc::kActionCount,
	"kActionNames must cover every input_pc::Action");

const char* menuKeyLabel(int keyCode, char* buffer, size_t size)
{
	const int fIndex = keyCode - 131;
	if (fIndex >= 0 && fIndex < 12) {
		std::snprintf(buffer, size, "F%d", fIndex + 1);
	}
	else {
		std::snprintf(buffer, size, "Tecla %d", keyCode);
	}
	return buffer;
}

int cycleMenuKey(int current)
{
	const int first = 131; // KEYCODE_F1
	const int last = 142;  // KEYCODE_F12
	if (current < first || current >= last) return first;
	return current + 1;
}

constexpr int kActionResetDefaults = 1;
constexpr int kActionSaveNow = 2;
constexpr int kActionCloseMenu = 3;
constexpr int kActionPresetPrecision = 4;
constexpr int kActionPresetAction = 5;
constexpr int kActionPresetBalanced = 6;

std::vector<Row> buildRows(int page)
{
	Config& cfg = config();
	std::vector<Row> rows;
	char buf[64];

	if (page == 0) {
		rows.push_back({"Teclado e mouse", RowKind::Bool, &cfg.keyboardMouseEnabled, nullptr, 0, 1, 0.05f, {}, "Liga/desliga teclado e mouse"});
		rows.push_back({"Captura relativa do cursor", RowKind::Bool, &cfg.mouseRelativeCapture, nullptr, 0, 1, 0.05f, {}, "Esconde o cursor durante o jogo"});
		rows.push_back({"Inverter eixo Y", RowKind::Bool, &cfg.mouseInvertY, nullptr, 0, 1, 0.05f, {}, ""});
		rows.push_back({"Inverter eixo X", RowKind::Bool, &cfg.mouseInvertX, nullptr, 0, 1, 0.05f, {}, ""});
		rows.push_back({"Sensibilidade horizontal", RowKind::Float, nullptr, &cfg.mouseSensX, 0.05f, 4.0f, 0.05f, {}, "Eixo X do mouse"});
		rows.push_back({"Sensibilidade vertical", RowKind::Float, nullptr, &cfg.mouseSensY, 0.05f, 4.0f, 0.05f, {}, "Eixo Y do mouse"});
		rows.push_back({"Sensibilidade a pe", RowKind::Float, nullptr, &cfg.mouseSensOnFoot, 0.05f, 3.0f, 0.05f, {}, ""});
		rows.push_back({"Sensibilidade em veiculo", RowKind::Float, nullptr, &cfg.mouseSensVehicle, 0.05f, 3.0f, 0.05f, {}, ""});
		rows.push_back({"Sensibilidade na mira", RowKind::Float, nullptr, &cfg.mouseSensAim, 0.05f, 3.0f, 0.05f, {}, ""});
		rows.push_back({"Tecla do menu", RowKind::MenuKey, nullptr, nullptr, 0, 0, 1.0f, menuKeyLabel(cfg.menuKey, buf, sizeof(buf)), "Tecla que abre este menu"});
		rows.push_back({"Logs de diagnostico", RowKind::Bool, &cfg.logInput, nullptr, 0, 1, 0.05f, {}, "Grava eventos de entrada no log"});
		rows.push_back({"Restaurar padrao", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Aplicar", "", kActionResetDefaults});
		rows.push_back({"Salvar agora", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Salvar", "", kActionSaveNow});
		rows.push_back({"Voltar ao jogo", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Fechar", "", kActionCloseMenu});
	}
	else if (page == 1) {
		rows.push_back({"Controle habilitado", RowKind::Bool, &cfg.gamepadEnabled, nullptr, 0, 1, 0.05f, {}, "Bluetooth / USB / mapeado"});
		rows.push_back({"Zona morta dos sticks", RowKind::Float, nullptr, &cfg.padDeadzone, 0.0f, 0.60f, 0.01f, {}, "Dead zone configuravel"});
		rows.push_back({"Sensibilidade do stick direito", RowKind::Float, nullptr, &cfg.padCamSens, 0.05f, 3.0f, 0.05f, {}, "Camera"});
		rows.push_back({"Curva do stick esquerdo", RowKind::Float, nullptr, &cfg.padMoveCurve, 1.0f, 3.0f, 0.05f, {}, "Resposta do movimento"});
		rows.push_back({"Limiar dos gatilhos", RowKind::Float, nullptr, &cfg.padTriggerThreshold, 0.05f, 0.95f, 0.05f, {}, "RT atira / LT mira"});
		rows.push_back({"Inverter X do controle", RowKind::Bool, &cfg.padInvertX, nullptr, 0, 1, 0.05f, {}, ""});
		rows.push_back({"Inverter Y do controle", RowKind::Bool, &cfg.padInvertY, nullptr, 0, 1, 0.05f, {}, ""});
		rows.push_back({"Perfil: equilibrado", RowKind::Preset, nullptr, nullptr, 0, 0, 1.0f, "Aplicar", "", kActionPresetBalanced});
		rows.push_back({"Perfil: precisao", RowKind::Preset, nullptr, nullptr, 0, 0, 1.0f, "Aplicar", "", kActionPresetPrecision});
		rows.push_back({"Perfil: acao", RowKind::Preset, nullptr, nullptr, 0, 0, 1.0f, "Aplicar", "", kActionPresetAction});
		rows.push_back({"Restaurar padrao", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Aplicar", "", kActionResetDefaults});
		rows.push_back({"Salvar agora", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Salvar", "", kActionSaveNow});
		rows.push_back({"Voltar ao jogo", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Fechar", "", kActionCloseMenu});
	}
	else {
		const Diagnostics d = diagnostics();
		auto info = [&rows](const char* label, std::string value, const char* hint) {
			Row r;
			r.label = label;
			r.kind = RowKind::Info;
			r.valueText = std::move(value);
			r.hint = hint;
			rows.push_back(std::move(r));
		};

		std::snprintf(buf, sizeof(buf), "%llu", d.keyboardEvents);
		info("Eventos de teclado", buf, "");
		std::snprintf(buf, sizeof(buf), "%llu", d.mouseEvents);
		info("Eventos de mouse", buf, "");
		std::snprintf(buf, sizeof(buf), "%llu", d.gamepadEvents);
		info("Eventos de controle", buf, "");

		std::snprintf(buf, sizeof(buf), "%.1f / %.1f", d.lastMouseX, d.lastMouseY);
		info("Delta do mouse (px)", buf, "mova o mouse para testar");

		std::snprintf(buf, sizeof(buf), "%.2f / %.2f", d.stickLX, d.stickLY);
		info("Stick esquerdo", buf, "");
		std::snprintf(buf, sizeof(buf), "%.2f / %.2f", d.stickRX, d.stickRY);
		info("Stick direito", buf, "");
		std::snprintf(buf, sizeof(buf), "%.2f / %.2f", d.triggerL, d.triggerR);
		info("Gatilhos LT / RT", buf, "");

		if (d.padConnected) {
			char nameBuf[96];
			std::snprintf(nameBuf, sizeof(nameBuf), "%s (id %d)", d.padName[0] ? d.padName : "controle", d.padDeviceId);
			info("Dispositivo conectado", nameBuf, "");
		}
		else {
			info("Dispositivo conectado", "Nenhum", "conecte um controle Bluetooth/USB");
		}

		std::string held;
					for (int i = 0; i < input_pc::kActionCount; ++i) {
			if ((d.heldMask & (1u << i)) != 0u) {
				held += kActionNames[i];
				held += "  ";
			}
		}
		if (held.empty()) held = "nenhuma acao pressionada";
		info("Acoes ativas", held, d.lastKeyLabel[0] ? d.lastKeyLabel : "");

		info("Precisao do mouse", std::to_string(static_cast<int>(config().mouseSensX * 100.0f)) + "%", "ajuste em Teclado e Mouse");
		rows.push_back({"Salvar agora", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Salvar", "", kActionSaveNow});
		rows.push_back({"Voltar ao jogo", RowKind::Action, nullptr, nullptr, 0, 0, 1.0f, "Fechar", "", kActionCloseMenu});
	}

	return rows;
}

void applyPreset(int action)
{
	Config& cfg = config();
	switch (action) {
		case kActionPresetBalanced:
			cfg.mouseSensX = 1.0f;
			cfg.mouseSensY = 1.0f;
			cfg.mouseSensOnFoot = 1.0f;
			cfg.mouseSensVehicle = 1.0f;
			cfg.mouseSensAim = 1.0f;
			cfg.padDeadzone = 0.18f;
			cfg.padCamSens = 1.0f;
			cfg.padMoveCurve = 1.35f;
			break;
		case kActionPresetPrecision:
			cfg.mouseSensX = 0.60f;
			cfg.mouseSensY = 0.60f;
			cfg.mouseSensAim = 0.50f;
			cfg.padDeadzone = 0.25f;
			cfg.padCamSens = 0.65f;
			cfg.padMoveCurve = 1.60f;
			break;
		case kActionPresetAction:
			cfg.mouseSensX = 1.60f;
			cfg.mouseSensY = 1.60f;
			cfg.mouseSensAim = 1.40f;
			cfg.padDeadzone = 0.12f;
			cfg.padCamSens = 1.60f;
			cfg.padMoveCurve = 1.10f;
			break;
		default:
			break;
	}
}

void runAction(int action)
{
	switch (action) {
		case kActionResetDefaults:
			resetConfigToDefaults();
			g_ui.dirty = true;
			break;
		case kActionSaveNow:
			saveConfig();
			g_ui.dirty = false;
			break;
		case kActionCloseMenu:
			closeMenu();
			break;
		case kActionPresetBalanced:
		case kActionPresetPrecision:
		case kActionPresetAction:
			applyPreset(action);
			g_ui.dirty = true;
			break;
		default:
			break;
	}
}

bool rowClickable(RowKind kind)
{
	return kind != RowKind::Info;
}

void adjustRow(Row& row, int direction)
{
	if (direction == 0) return;
	switch (row.kind) {
		case RowKind::Bool:
			if (row.boolValue) *row.boolValue = (direction > 0);
			g_ui.dirty = true;
			break;
		case RowKind::Float:
			if (row.floatValue) {
				*row.floatValue = std::clamp(*row.floatValue + row.step * static_cast<float>(direction),
						row.minValue, row.maxValue);
				g_ui.dirty = true;
			}
			break;
		case RowKind::MenuKey: {
			Config& cfg = config();
			cfg.menuKey = cycleMenuKey(cfg.menuKey);
			g_ui.dirty = true;
			break;
		}
		case RowKind::Action:
		case RowKind::Preset:
			runAction(row.actionId);
			break;
		default:
			break;
	}
}

void activateRow(Row& row)
{
	switch (row.kind) {
		case RowKind::Bool:
			if (row.boolValue) *row.boolValue = !*row.boolValue;
			g_ui.dirty = true;
			break;
		case RowKind::MenuKey: {
			Config& cfg = config();
			cfg.menuKey = cycleMenuKey(cfg.menuKey);
			g_ui.dirty = true;
			break;
		}
		case RowKind::Action:
		case RowKind::Preset:
			runAction(row.actionId);
			break;
		default:
			break;
	}
}

std::string rowValueText(const Row& row)
{
	char buf[96];
	switch (row.kind) {
		case RowKind::Bool:
			return (row.boolValue && *row.boolValue) ? "LIGADO" : "DESLIGADO";
		case RowKind::Float:
			std::snprintf(buf, sizeof(buf), "%.2f", row.floatValue ? *row.floatValue : 0.0f);
			return buf;
		case RowKind::MenuKey:
			return row.valueText;
		case RowKind::Action:
		case RowKind::Preset:
			return row.valueText;
		case RowKind::Info:
		default:
			return row.valueText;
	}
}

} // namespace

void renderMenu(ImGuiRenderer* renderer, float screenW, float screenH)
{
	if (!renderer) return;
	if (!isMenuOpen()) return;

	const MenuInput in = menuInputSnapshot();
	std::vector<Row> rows = buildRows(g_ui.page);
	if (rows.empty()) return;

	const float W = std::max(480.0f, screenW);
	const float H = std::max(320.0f, screenH);
	const float unit = std::min(W, H);

	const float fs = std::max(13.0f, unit * 0.0215f);
	const float rowH = std::max(22.0f, fs * 1.85f);
	const float pad = fs * 1.1f;

	const float panelW = std::clamp(W * 0.66f, 460.0f, 1020.0f);
	const float headerH = fs * 2.15f;
	const float tabH = fs * 1.85f;
	const float footerH = fs * 2.1f;
	const float panelH = std::min(H * 0.86f,
			headerH + tabH + pad + rowH * static_cast<float>(rows.size()) + footerH);

	const float px = (W - panelW) * 0.5f;
	const float py = (H - panelH) * 0.5f;

	// ---- Dim the game behind the menu (SA-MP PC menu feel) ----
	renderer->drawRect(ImVec2(0.0f, 0.0f), ImVec2(W, H), ImColor(0, 0, 0, 150), true);

	// ---- Panel + border ----
	renderer->drawRect(ImVec2(px, py), ImVec2(px + panelW, py + panelH), ImColor(18, 18, 20, 235), true);
	renderer->drawRect(ImVec2(px, py), ImVec2(px + panelW, py + panelH), ImColor(232, 163, 61, 230), false, 2.0f);

	// ---- Header (amber bar, like the SA-MP/ GTA window titles) ----
	renderer->drawRect(ImVec2(px, py), ImVec2(px + panelW, py + headerH), ImColor(232, 163, 61, 240), true);
	renderer->drawText(ImVec2(px + pad, py + (headerH - fs) * 0.5f), ImColor(24, 20, 12, 255),
			"CONTROLES - SA-MP MOBILE", true, fs);
	const std::string pageLabel = std::string(kPageTitles[g_ui.page]);
	const float pageLabelW = renderer->calculateTextSize(pageLabel, fs * 0.86f).x;
	renderer->drawText(ImVec2(px + panelW - pad - pageLabelW, py + (headerH - fs * 0.86f) * 0.5f),
			ImColor(40, 30, 16, 255), pageLabel, true, fs * 0.86f);

	// ---- Tabs ----
	const float tabY = py + headerH;
	const float tabW = panelW / static_cast<float>(kPageCount);
	for (int i = 0; i < kPageCount; ++i) {
		const float tx = px + tabW * static_cast<float>(i);
		const bool active = (i == g_ui.page);
		renderer->drawRect(ImVec2(tx, tabY), ImVec2(tx + tabW, tabY + tabH),
				active ? ImColor(44, 62, 88, 255) : ImColor(28, 28, 32, 255), true);
		renderer->drawRect(ImVec2(tx, tabY + tabH - 2.0f), ImVec2(tx + tabW, tabY + tabH),
				active ? ImColor(232, 163, 61, 255) : ImColor(60, 60, 66, 255), true);
		const float tw = renderer->calculateTextSize(kPageTitles[i], fs * 0.95f).x;
		renderer->drawText(ImVec2(tx + (tabW - tw) * 0.5f, tabY + (tabH - fs * 0.95f) * 0.5f),
				active ? ImColor(255, 236, 200, 255) : ImColor(178, 178, 184, 255),
				kPageTitles[i], true, fs * 0.95f);
	}

	// ---- Rows ----
	const float listX = px + pad;
	const float listY = tabY + tabH + pad * 0.5f;
	const float listW = panelW - pad * 2.0f;

	// The pointer may still be captured on the first frame: draw the cursor at the panel
	// centre so keyboard/gamepad users always see where the menu focus is.
	const float cursorX = in.cursorValid ? in.cursorX : (px + panelW * 0.5f);
	const float cursorY = in.cursorValid ? in.cursorY : (py + panelH * 0.5f);

	int hovered = -1;
	if (in.cursorValid) {
		for (size_t i = 0; i < rows.size(); ++i) {
			const float ry = listY + rowH * static_cast<float>(i);
			if (in.cursorX >= listX && in.cursorX <= listX + listW
					&& in.cursorY >= ry && in.cursorY <= ry + rowH) {
				hovered = static_cast<int>(i);
				break;
			}
		}
	}

	// Tab strip clicks.
	if (in.clickPressed && in.cursorValid && in.cursorY >= tabY && in.cursorY <= tabY + tabH) {
		const int idx = static_cast<int>((in.cursorX - px) / tabW);
		if (idx >= 0 && idx < kPageCount) {
			g_ui.page = idx;
			g_ui.selection = 0;
			g_ui.dragging = false;
			g_ui.dragRow = -1;
			rows = buildRows(g_ui.page);
		}
	}

	g_ui.selection = std::clamp(g_ui.selection, 0, static_cast<int>(rows.size()) - 1);

	for (size_t i = 0; i < rows.size(); ++i) {
		Row& row = rows[i];
		const float ry = listY + rowH * static_cast<float>(i);
		const bool selected = (static_cast<int>(i) == g_ui.selection);
		const bool hover = (static_cast<int>(i) == hovered);

		if (selected) {
			renderer->drawRect(ImVec2(listX, ry), ImVec2(listX + listW, ry + rowH),
					ImColor(44, 62, 88, 235), true);
			renderer->drawRect(ImVec2(listX, ry), ImVec2(listX + 3.0f, ry + rowH),
					ImColor(232, 163, 61, 255), true);
		}
		else if (hover) {
			renderer->drawRect(ImVec2(listX, ry), ImVec2(listX + listW, ry + rowH),
					ImColor(38, 38, 44, 220), true);
		}

		const float textY = ry + (rowH - fs) * 0.5f;
		const ImColor labelColor = rowClickable(row.kind) ? ImColor(238, 238, 242, 255)
				: ImColor(170, 170, 178, 255);
		renderer->drawText(ImVec2(listX + pad * 0.5f, textY), labelColor, row.label, true, fs);

		const std::string valueText = rowValueText(row);
		const float valueW = renderer->calculateTextSize(valueText, fs * 0.92f).x;

		if (row.kind == RowKind::Float && row.floatValue) {
			// Slider track behind the value.
			const float trackW = listW * 0.34f;
			const float trackX = listX + listW - trackW - pad * 0.5f;
			const float trackY = ry + rowH * 0.5f - 3.0f;
			const float t = std::clamp((*row.floatValue - row.minValue) / std::max(1e-6f, row.maxValue - row.minValue), 0.0f, 1.0f);
			renderer->drawRect(ImVec2(trackX, trackY), ImVec2(trackX + trackW, trackY + 6.0f), ImColor(52, 52, 58, 255), true);
			renderer->drawRect(ImVec2(trackX, trackY), ImVec2(trackX + trackW * t, trackY + 6.0f), ImColor(232, 163, 61, 255), true);
			renderer->drawText(ImVec2(trackX - valueW - pad * 0.5f, textY), ImColor(255, 214, 140, 255), valueText, true, fs * 0.92f);
		}
		else {
			const ImColor valueColor = (row.kind == RowKind::Bool)
					? ((row.boolValue && *row.boolValue) ? ImColor(120, 220, 140, 255) : ImColor(220, 120, 120, 255))
					: ImColor(255, 214, 140, 255);
			renderer->drawText(ImVec2(listX + listW - valueW - pad * 0.5f, textY), valueColor, valueText, true, fs * 0.92f);
		}

		if (row.hint && row.hint[0] && static_cast<int>(i) == g_ui.selection) {
			const float hintW = renderer->calculateTextSize(row.hint, fs * 0.62f).x;
			renderer->drawText(ImVec2(listX + listW - hintW - pad * 0.5f, ry + rowH - fs * 0.78f),
					ImColor(150, 150, 158, 255), row.hint, true, fs * 0.62f);
		}
	}

	// ---- Mouse interaction on rows ----
	if (in.clickPressed && hovered >= 0 && hovered < static_cast<int>(rows.size())) {
		g_ui.selection = hovered;
		Row& row = rows[hovered];
		if (row.kind == RowKind::Float && row.floatValue) {
			g_ui.dragging = true;
			g_ui.dragRow = hovered;
			g_ui.dragStartCursorX = in.cursorX;
			g_ui.dragStartValue = *row.floatValue;
			g_ui.dragWidth = std::max(40.0f, listW * 0.34f);
		}
		else {
			activateRow(row);
		}
	}

	// Slider dragging writes straight into the config so the reference stays valid.
	if (g_ui.dragging && g_ui.dragRow >= 0 && g_ui.dragRow < static_cast<int>(rows.size())) {
		Row& row = rows[g_ui.dragRow];
		if (row.floatValue && row.kind == RowKind::Float) {
			const float delta = (in.cursorX - g_ui.dragStartCursorX) / g_ui.dragWidth;
			*row.floatValue = std::clamp(g_ui.dragStartValue + delta * (row.maxValue - row.minValue),
					row.minValue, row.maxValue);
			g_ui.dirty = true;
		}
		if (!in.clickHeld) {
			g_ui.dragging = false;
			g_ui.dragRow = -1;
		}
	}

	// ---- Keyboard / gamepad navigation ----
	if (in.navUp && g_ui.selection > 0) {
		g_ui.selection--;
	}
	if (in.navDown && g_ui.selection + 1 < static_cast<int>(rows.size())) {
		g_ui.selection++;
	}
	if (in.navLeft || in.navRight) {
		adjustRow(rows[g_ui.selection], in.navRight ? 1 : -1);
	}
	if (in.accept) {
		activateRow(rows[g_ui.selection]);
	}
	if (in.back) {
		closeMenu();
	}

	// ---- Footer ----
	const float footerY = py + panelH - footerH;
	renderer->drawRect(ImVec2(px, footerY), ImVec2(px + panelW, footerY + 1.0f), ImColor(70, 70, 78, 255), true);
	const char* help = "Setas/WASD: navegar   Enter/A: alterar   ESC/B: fechar   Mouse: clicar e arrastar";
	renderer->drawText(ImVec2(px + pad, footerY + (footerH - fs * 0.8f) * 0.5f), ImColor(196, 196, 204, 255),
			help, true, fs * 0.8f);
	const char* saveState = g_ui.dirty ? "alteracoes nao salvas" : "configuracao salva";
	const float saveW = renderer->calculateTextSize(saveState, fs * 0.72f).x;
	renderer->drawText(ImVec2(px + panelW - pad - saveW, footerY + (footerH - fs * 0.72f) * 0.5f),
			g_ui.dirty ? ImColor(240, 190, 90, 255) : ImColor(130, 200, 150, 255), saveState, true, fs * 0.72f);

	// ---- Cursor ----
	{
		const ImVec2 c(cursorX, cursorY);
		renderer->drawTriangle(ImVec2(c.x + 1.0f, c.y + 1.0f), ImVec2(c.x + 1.0f, c.y + 17.0f),
				ImVec2(c.x + 13.0f, c.y + 12.0f), ImColor(0, 0, 0, 210), true);
		renderer->drawTriangle(c, ImVec2(c.x, c.y + 16.0f), ImVec2(c.x + 12.0f, c.y + 11.0f),
				ImColor(255, 255, 255, 245), true);
	}
}

} // namespace InputPc
