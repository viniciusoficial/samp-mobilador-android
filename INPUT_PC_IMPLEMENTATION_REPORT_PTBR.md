# Relatório de Implementação — Teclado, Mouse e Gamepad nativos + Interface PT-BR
**Projeto:** SA-MP Mobile 2.10 (`xiaoniao-samp-mobile-main`)
**Data:** 01/12/2026
**Escopo desta etapa:** alteração de código-fonte, verificação estática/sintática e testes de host. **Nenhum build Android e nenhum APK foi gerado**, conforme instrução explícita.

---

## 1. Resumo executivo

Foi criado um módulo nativo novo, `InputPc`, que passa a ser a **única fonte de estado de entrada** do jogo para teclado, mouse e gamepad. O Java (Activity) apenas capta eventos do Android, arbitra foco/overlays e encaminha por JNI; nenhuma regra de jogo (movimento, câmera, tiro, mira, veículo) é decidida em Java, em C++ espalhado ou em ImGui.

O caminho de câmera do mouse reaproveita exatamente o pipeline que o touch já usava: o delta relativo do mouse é somado ao delta de look do frame e entra em `TouchHud::queryWidgetTouched(WIDGET_LOOK)` via `g_frameLookVecX/Y` — a mesma rota do `CCam`/`WIDGET_LOOK` do jogo original, sem segundo multiplicador de sensibilidade e sem dependência da taxa de quadros.

Além disso:

* O menu de configuração desktop (estilo SA-MP PC) foi implementado como camada modal nativa (`kOverlayDesktopMenu`), navegável por mouse, teclado e controle, com persistência versionada em `SAMP/input_pc.json`.
* A interface foi traduzida para **PT-BR como idioma padrão** (`values/strings.xml`), com o chinês original preservado em `values-zh/strings.xml` e o inglês em `values-en/`.
* Foram adicionados testes de host do núcleo puro de entrada (`InputPcCore.h`) e do árbitro de overlays.

---

## 2. O que foi e o que não foi feito

| Item | Situação |
|---|---|
| Implementação no código-fonte | **Feito** |
| Testes de host do núcleo (lógica pura) | **Feito e executado** (132 + 74 verificações, 0 falhas) |
| Verificação sintática dos TUs que compilam no host | **Feito** (`InputPc.cpp`, `DesktopInputMenu.cpp`) |
| Build Android (Gradle/NDK/`libGTASA.so`) | **Não feito** (proibido nesta etapa) |
| Geração de APK | **Não feito** (proibido nesta etapa) |
| Teste em dispositivo físico (mouse/gamepad reais) | **Não feito** (sem device no ambiente) |
| Tradução PT-BR de 100% dos literais dinâmicos em C++ de UI legada | **Parcial e documentado** (seção 9.4) |

---

## 3. Arquitetura de entrada unificada

```
Android (UI thread)
 ├─ SAMP.onKeyDown/onKeyUp ─────────────► GameInputArbiter.onKeyDown/Up
 ├─ SAMP.onGenericMotionEvent ──────────► GameInputArbiter.onGenericMotionEvent
 ├─ SAMP.onTouchEvent (mouse primário) ─► GameInputArbiter.onTouchEvent
 ├─ View.OnCapturedPointerListener ─────► GameInputArbiter.onCapturedPointerEvent
 └─ InputManager.InputDeviceListener ───► GameInputArbiter.onGamepadDisconnected
                                                │
                                                │ JNI (Java.cpp, thread-safe, fila/mutex)
                                                ▼
                                    InputPc (fonte única de estado)
                                     • onKeyboardKey / onGamepadKey / onGamepadAxis
                                     • onGamepadConnection / onMouseMove / onMouseButton / onMouseScroll
                                     • setOverlayFocus / clearAll
                                                │
                                                │ consumeFrame(dt, contexto, overlay) — 1x por frame lógico
                                                ▼
                                   InputPc::FrameSample (heldMask, pressedMask,
                                   lookDX/DY, moveLR/UD, dpadUD, wheel, edges…)
                                                │
                       ┌────────────────────────┼───────────────────────────┐
                       ▼                        ▼                           ▼
        TouchHud frame merge        TouchHud::queryWidgetTouched      Pad / LocalPlayerKeys
        (g_frame.*, activeKeyMask)  (WIDGET_LOOK → CCam)              (ações SA-MP)
```

Regras de propriedade aplicadas:

* Java **nunca** decide gameplay; só filtra repetição de tecla (`repeatCount == 0`), evita reenvio para a IME quando o chat está focado e libera tudo ao perder foco/pausar.
* O C++ resolve tudo por frame, a partir de um snapshot imutável (`FrameSample`).
* Overlays (chat, CEF, dialog, HUD editor, menu desktop, teclado nativo) têm prioridade e **suspendem** o estado do jogo; ao voltarem ao jogo nada fica preso.
* Touch continua sendo fonte independente e **nunca é sobrescrito**: o merge usa `|=`/`=` apenas quando o campo ainda está zerado pelo touch.

---

## 4. Câmera do mouse — mesma via nativa do touch

Cadeia efetiva (idêntica à do touch, com o delta do PC somado antes da conversão):

1. `InputPc::onMouseMove(dx, dy, absX, absY)` acumula o deslocamento relativo (captura de ponteiro) ou a diferença de posição absoluta (hover).
2. `InputPc::consumeFrame()` aplica, **em unidades de pixel**:
   * `scaleLookPixels(pixels, sensX/sensY, contextSens, invert)` — sensibilidade global × sensibilidade do contexto (a pé / veículo / mira) e inversão;
   * `clampLookUnits(..., 420)` — teto por frame, igual ao clamp que o touch já usava.
   * Mouse parado ⇒ delta exatamente `0` (teste `testMouseStationary`).
3. `TouchHud` faz `rawLookDX = frame.lookDeltaX + extDX * lookSens + pcInput.lookDX` (e o mesmo em Y).
4. `dpiNorm = 1080 / screenH` e `kPixelToGtaLook = 5.0f` → `g_frameLookVecX/Y` (clamp ±420).
5. `queryWidgetTouched(WIDGET_LOOK)` consome `g_frameLookVecX/Y` → `CCam` (mesmo caminho do dedo na tela).

Consequências verificadas no código:

* **Sem duplo scale**: a sensibilidade do menu é aplicada uma única vez, no passo 2; o passo 4 é o mesmo multiplicador que o touch já sofre.
* **Sem dependência de FPS**: o delta vem do evento (deslocamento do dispositivo), não de `dt`.
* **A pé, em veículo e na mira**: `mouseSensOnFoot`, `mouseSensVehicle` e `mouseSensAim` entram por contexto; `padCamSens` faz o equivalente para o analógico direito.
* **Inversão X/Y** por eixo, independente para mouse e para controle.
* **Aeronave**: o look do PC também alimenta o orbit manual de 360° (`g_airCamYawOff/PitchOff`) e renova `g_airCamHoldUntilMs`.

---

## 5. Teclado

### 5.1 Captura e anti-tecla-presa

* `KeyEvent` chega por `GameInputArbiter.onKeyDown/onKeyUp` → `dispatchHardwareKeyToNative` → fila thread-safe em `Java.cpp` → `InputPc::onKeyboardKey(keyCode, isDown)` **e** `TouchHud::handleHardwareKey` (UI/comandos).
* Repetição automática (`repeatCount != 0`) é descartada no Java, então ações de borda não disparam várias vezes.
* `clearAll()` (chamado em `ACTION_CANCEL`, perda de foco, `onPause`, abertura de chat/CEF/menu, troca de contexto) zera holds, edges e deltas pendentes.
* Ao abrir chat/IME, `clearHardwareKeys()` roda antes de mostrar o teclado: o personagem não continua correndo enquanto o usuário digita.
* F9 (configurável) abre/fecha o menu desktop e **zera** o estado do jogo ao alternar.

### 5.2 Resolução por contexto (`resolveKeyboardActions`)

| Tecla | A pé | Em veículo / aeronave |
|---|---|---|
| W / S / A / D | movimento analógico (merge digital, diagonais preservadas) | W/S = acelerar/frear analógico (0–255); A/D = direção |
| Setas | olhar (via `VKey`s de navegação + `dpadUD`) | ↑/↓ = *pitch/lean* separado de W/S (`dpadUD`), ←/→ = direção |
| Shift | pular | freio de mão |
| Espaço | correr | freio de mão |
| Ctrl | atirar | atirar |
| Alt | andar devagar | atirar |
| C | agachar (estado contínuo enviado a `NotifyLocalHardwareCrouchKey`) | buzina |
| H | Ctrl-back (ré no SA-MP) | buzina/agachar (paridade `Pad.cpp`) |
| Q / E | olhar esquerda / direita (Q+E = olhar para trás) | idem |
| F / Enter | entrar/sair, interagir (`SecondaryAttack`) | idem |
| TAB | ação (`Action`) + placar na camada de UI | idem |
| Y / N | sim / não em diálogo de servidor | idem |
| 2 | gear/número | gear de pouso em avião (`Submission`) |
| G | entrar como passageiro (UI) | idem |
| Ctrl-esq/dir (solta) | `SendSpawn` (UI) | idem |
| F1–F12 | F1–F4/F9/F11/F12 mapeados como `VKey`; F5 netstats, F6/T chat, F7 chat, F8 screenshot, F10 stats de servidor | idem |
| Backspace/Delete/Insert/Home/End/PageUp/PageDown | mapeados como `VKey` (disponíveis para menu e atalhos) | idem |
| ESC | fecha o modal nativo do topo (menu desktop, editor, CEF, teclado) | idem |

O `switch` legado de `TouchHud::handleHardwareKey` foi reduzido a comandos de **UI/serviço** (chat, placar, netstats, screenshot, spawn, gear, classes de arma, voz). Todo o gameplay foi removido de lá e passou a ser resolvido em `InputPc`, evitando dupla execução.

---

## 6. Mouse

* **Captura de ponteiro** (`requestPointerCapture`, Android 8+): cursor escondido e deltas relativos enquanto o gameplay é dono do mouse.
* Política `InputPc::wantsMouseCapture()`: captura **somente** quando `keyboardMouseEnabled && mouseRelativeCapture && !menuAberto && !overlayFocado`; em menu/chat/CEF/dialog o cursor do sistema volta (o menu precisa dele).
* `SAMP.updatePointerCapture()` é chamado em `onGenericMotionEvent`, `onKeyDown/Up`, `onWindowFocusChanged`, `onPause` e na instalação do listener — captura e liberação acompanham o estado real.
* **Botões**: `ACTION_BUTTON_PRESS/RELEASE` com `getActionButton()` (fallback `getButtonState()`): esquerdo = atirar/confirmar, direito = mira, meio = ação secundária; ao soltar, o estado é sempre liberado.
* **Roda**: `AXIS_VSCROLL`/`AXIS_HSCROLL` → `onMouseScroll` → troca de arma (notches, com borda para não repetir) e rolagem no menu.
* **Sem captura** (hover): o delta é calculado por diferença de posição absoluta, então o mouse também funciona quando o sistema não permite `requestPointerCapture` (drivers/Android antigo).
* Mouse primário em `onTouchEvent` é roteado para o mesmo estado (nada é enviado como toque de HUD).

---

## 7. Gamepad

* **Conexão**: `InputDeviceListener` → `onGamepadDisconnected` limpa eixos e libera tudo; `onGenericMotionEvent` (source `JOYSTICK`) marca `padConnected` e envia nome do dispositivo.
* **Sticks**: esquerdo = movimento analógico (merge com WASD preservando diagonais), direito = câmera (`padCameraDelta`: deadzone radial + curva + inversão + `padCamSens`).
* **Gatilhos**: `AXIS_LTRIGGER`/`AXIS_BRAKE` e `AXIS_RTRIGGER`/`AXIS_GAS` com limiar configurável (`padTriggerThreshold`, 0.05–0.95) e borda de pressionamento (`g_padFirePrev`) para não repetir tiro.
* **D-pad**: hat → `dpadUD` (pitch/lean em veículo) e navegação de menu.
* **Botões** (remapeáveis no menu): A=pular, B=agachar/buzina, X=ação secundária, Y=ação (TAB), L1/R1=olhar, L2=freio de mão, R2=atirar, L3=andar devagar, R3=gear, Start=ação, Select=secundária; `InputPc::Config` guarda o mapa por ação.
* **Liberação garantida** em `ACTION_CANCEL`, foco perdido, pausa, desconexão e abertura de overlay (`clearAll`).
* Limiar de `axisInitialized` evita enxugar eixos não inicializados (primeiro evento envia tudo, depois só o que mudou).

---

## 8. Menu desktop de configuração

* Novo arquivo `UI/DesktopInputMenu.cpp`, desenhado com o `ImGuiRenderer` (draw lists) + hit-test próprio, sem depender de `ImGuiIO`; usa **cursor virtual** alimentado pelo `MenuInput`.
* Camada modal `InputArbiter::kOverlayDesktopMenu` (`1u << 10`): bloqueia touch do GTA, entra no Back/ESC (`NativeBackTarget::DesktopMenu`, prioridade logo após o teclado do ImGui) e fica acima do editor de HUD.
* Abas em PT-BR:
  1. **Teclado e Mouse** — ativar/desativar, sensibilidade X/Y, sensibilidade a pé/veículo/mira, inversão, captura relativa, tecla do menu.
  2. **Controle** — ativar, deadzone, curva, sensibilidade da câmera, limiar de gatilho, inversão, mapa de botões por ação.
  3. **Diagnóstico** — pacote de ações pressionadas, último keycode/eixo, sticks, gatilhos, dispositivo conectado, contadores de eventos.
* Navegação: mouse (clique/roda), teclado (↑↓←→, Enter/Espaço, Esc) e gamepad (D-pad/stick, A/B).
* Ações: salvar agora, restaurar padrões, fechar; alterações são gravadas em `SAMP/input_pc.json` (escrita atômica via `.tmp` + rename).
* **Persistência tolerante**: `version` no arquivo, valores faltando/ inválidos caem no default, e todos os campos passam por `sanitizeConfig()` (clamps) na leitura **e** na gravação. JSON antigo/parcial é aceito.
* *Seed*: na primeira execução o arquivo é semeado a partir de `settings.json` (`km_enabled`, `cam_sens_*`, `invert_look`, `joypad_invert_*`), preservando o que o jogador já tinha configurado.
* Chaves do arquivo: `version`, `keyboard_mouse_enabled`, `gamepad_enabled`, `mouse_relative_capture`, `mouse_invert_x/y`, `mouse_sens_x/y/onfoot/vehicle/aim`, `pad_deadzone`, `pad_cam_sens`, `pad_move_curve`, `pad_trigger_threshold`, `pad_invert_x/y`, `menu_key`, `show_diagnostics`, `log_input`.

---

## 9. PT-BR

### 9.1 Recursos Android

* `app/src/main/res/values/strings.xml` reescrito em **PT-BR** (332 strings — mesma contagem de chaves do original, nenhuma chave perdida ou adicionada).
* `values-zh/strings.xml` = cópia fiel do original chinês (o comentário original sobre o manifesto também foi mantido).
* `values-en/strings.xml` permanece intacto (inglês).
* Verificação: contagem de chaves idêntica nas três pastas e XML bem-formado nas três.

### 9.2 Seleção de idioma

* `LocaleManager`: novo `LANG_PT = "pt"`; `detectSystemLanguage()` devolve `pt` para dispositivos pt, `zh` para chinês, `en` para inglês e **PT-BR como padrão** para qualquer outro; `localeFor()` devolve `pt_BR`; `normalize()` aceita `pt-BR`/`pt_BR`/`pt-PT` como `pt`.
* Padrões alterados para PT-BR: `ClientSettings.DEFAULTS["app_language"] = "pt"` e `Settings::m_language = "pt"`.
* Dropdown de idioma do launcher passa a oferecer **Português (BR) / English / 中文**, com o item atual pré-selecionado.

### 9.3 Literais dinâmicos (I18n)

* `I18n` ganhou resolução em três níveis: PT (`I18nPtBr`) → EN (`I18nZhEn`) → literal. Em modo PT **nunca aparece chinês** para os literais que já têm tradução inglesa.
* Novo `I18nPtBr` cobre os 38 literais que **não** existiam na tabela inglesa (fluxo de atualização/instalador, cabeçalhos de diagnóstico de crash) + mensagens de inicialização do SAMP. Sem esses 38, eles apareceriam em chinês no modo PT.
* Erros de extração de pacotes (`ArchiveExtractor.cpp`) traduzidos para PT-BR (0 linhas em chinês no arquivo).

### 9.4 Limitação conhecida (documentada, não escondida)

A tabela `I18nZhEn` tem 893 entradas e cobre 534 dos 570 literais dinâmicos; os 36 restantes eram justamente os de atualização/diagnóstico, agora cobertos por `I18nPtBr`. Os 534 literais restantes aparecem **em inglês** no modo PT-BR (fallback), não em chinês. Traduzir os 534 restantes é trabalho de conteúdo, não de estrutura: basta adicionar `PT.put("literal chinês", "texto PT-BR")` em `I18nPtBr`, sem tocar em nenhum ponto de chamada.

---

## 10. Arquivos alterados/criados

**Novos**
* `app/src/main/cpp/SAMPMOBILE/InputPcCore.h` — núcleo puro (estado, mapeamentos, matemática de câmera/stick/gatilho), testável no host.
* `app/src/main/cpp/SAMPMOBILE/InputPc.h` / `InputPc.cpp` — fachada única (eventos, `consumeFrame`, config JSON, diagnóstico).
* `app/src/main/cpp/SAMPMOBILE/UI/DesktopInputMenu.cpp` — menu desktop PT-BR.
* `tests/native/core/test_input_pc_core.cpp` — 10 casos de teste do núcleo.
* `app/src/main/res/values-zh/strings.xml` — chinês original preservado.
* `app/src/main/java/com/sampmobile/launcher/utils/I18n.java`, `I18nPtBr.java`.
* `INPUT_PC_IMPLEMENTATION_REPORT_PTBR.md` (este arquivo).

**Modificados**
* `UI/TouchHud/TouchHud.cpp` — merge do `FrameSample`, câmera, remoção do estado de teclado legado (`g_hw*`), `InputPc::initialize()`.
* `InputArbiterCore.h` / `InputArbiter.cpp` — camada `kOverlayDesktopMenu` e alvo de Back.
* `UI/UI.cpp` — chamada de `InputPc::renderMenu(...)` no passe de UI.
* `Java/Java.cpp` — 10 funções JNI novas + roteamento de teclado para `InputPc::onKeyboardKey`.
* `app/src/main/java/com/sampmobile/game/SAMP.java` — natives, Host, `onGenericMotionEvent`, captura de ponteiro, listener de dispositivos, `updatePointerCapture`.
* `app/src/main/java/com/sampmobile/game/ui/GameInputArbiter.java` — arbitragem de mouse/gamepad/foco/captura.
* `Settings.cpp`, `ClientSettings.java`, `LocaleManager.java`, `SettingsPageFragment.java` — idioma padrão PT-BR e seletor.
* `Archive/ArchiveExtractor.cpp` — mensagens em PT-BR.
* `app/src/main/res/values/strings.xml` — PT-BR.
* `tests/native/core/test_input_arbiter.cpp`, `tests/native/CMakeLists.txt` — cobertura da nova camada modal.

> Não foi necessário alterar `CMakeLists.txt`: o projeto usa `file(GLOB ...)` em `SAMPMOBILE/*.cpp|*.h` e `UI/**/*.cpp`, então os arquivos novos entram no build automaticamente.

---

## 11. Verificações executadas

| Verificação | Comando | Resultado |
|---|---|---|
| Núcleo de entrada (host) | `g++ -std=c++20 -Wall -Wextra -I app/src/main/cpp/SAMPMOBILE -I tests/native tests/native/core/test_input_pc_core.cpp` | **132 checks, 0 failed** |
| Árbitro de overlays (host) | idem para `test_input_arbiter.cpp` | **74 checks, 0 failed** |
| Sintaxe `InputPc.cpp` | `g++ -std=c++20 -fsyntax-only -Wall -Wextra` (+ stubs `jni.h`, `android/log.h`, RapidJSON, spdlog) | **sem saída de erro/warning** |
| Sintaxe `DesktopInputMenu.cpp` | idem (+ ImGui) | **sem saída de erro/warning** |
| Chaves de string | comparação `values` × `values-zh` × `values-en` | **332/332/332**, sem faltantes/sobrando |
| XML dos três `strings.xml` | parser XML | **bem-formados** |
| Chinês residual em `strings.xml` e `ArchiveExtractor.cpp` | `grep -P "[\x{4e00}-\x{9fff}]"` | **0 ocorrências** |
| Paridade JNI | nomes `Java_com_sampmobile_game_SAMP_*` × `native` em `SAMP.java` | **todas resolvidas** |
| Balanceamento sintático dos Java alterados | contagem de `{}`/`()` fora de strings/comentários | **0/0 em todos** |

Casos cobertos pelos testes de host: mouse parado (delta 0), delta positivo/negativo, inversão de Y, sensibilidade 0/baixa/alta com clamp, overlay/foco cancelando entrada, held/pressed/released, resolução por contexto (a pé × veículo), mapeamento de keycodes Android, matemática de gamepad (deadzone, curva, stick→pad, gatilho), roda do mouse, e as prioridades de Back do árbitro incluindo o menu desktop.

### O que **não** pôde ser verificado aqui

* `TouchHud.cpp`, `InputArbiter.cpp`, `Java.cpp` e `UI.cpp` **não compilam no host**: dependem de `GlossHook` (Android-only), headers do `libGTASA` e do toolchain do NDK. A verificação nesses arquivos foi revisão estática (assinaturas × chamadas, símbolos órfãos, includes) — os símbolos legados (`g_hwHeldBKeys`, `g_hwW*`, `g_hwDpad*`, `g_hwLR/UD`, `g_hwPending*`, `recomputeHwAxes`) foram removidos por completo (0 referências).
* Java não foi compilado (sem `javac`/`android.jar` no ambiente): verificação por balanceamento, revisão de assinaturas e paridade de natives.
* Nenhum dispositivo físico: mouse/gamepad reais, Bluetooth e captura de ponteiro não foram exercitados.

---

## 12. Erros encontrados e corrigidos durante a verificação

1. **`Action` fora do namespace** em `DesktopInputMenu.cpp` (`Action::AnalogRight`) — detectado pelo compilador; corrigido para `input_pc::Action` e o laço passou a usar `input_pc::kActionCount`.
2. **`kActionNames` incompleto** (14 entradas para 18 ações, com rótulos desalinhados) — completado para 18 e protegido por `static_assert` contra regressão.
3. **Teclado nunca chegava ao `InputPc`** — `InputPc::onKeyboardKey` existia mas não era chamado em nenhum ponto; agora é o primeiro passo do processamento de teclas em `Java.cpp`.
4. **`InputPc::initialize()` não era chamado** — a configuração só era carregada de forma preguiçosa; agora é inicializada em `TouchHud::initialize()`.
5. **Inicialização prematura travando o carregamento** — `ensureInitialized()` marcava "inicializado" antes de existir diretório de jogo, o que impediria ler `SAMP/input_pc.json` na sessão; agora só inicializa quando `Client::gameDir()` existe.
6. **Contexto `Overlay` não bloqueava gameplay** — telas de carregamento (`HudContext::Hidden`) podiam deixar teclas ativas; agora `Context::Overlay` também engole e libera tudo.
7. **Look do mouse não renovava o hold da câmera de aeronave** — `g_airCamHoldUntilMs` só olhava o touch; agora considera o delta do PC.
8. **`<cstdlib>` ausente** em `InputPc.cpp` (uso de `strtof`).
9. **Botão do mouse ambíguo** em `ACTION_BUTTON_PRESS/RELEASE` — passou a usar `getActionButton()` com fallback para `getButtonState()`.
10. **`updatePointerCapture()` ausente em `onPause`/`onWindowFocusChanged`** — o cursor podia continuar capturado fora do jogo.

Nenhum erro foi escondido com `try/catch` genérico, `#if 0` ou comentário: os `try/catch` existentes são os do próprio projeto para APIs opcionais do Android (captura de ponteiro, listener de dispositivos), sempre com log e degradação explícita.

---

## 13. Comportamento preservado

* Touch HUD, editor de HUD, CLEO, CEF, TextDraw, scoreboard, chat, diálogos e menus nativos continuam funcionando; o estado do PC é **somado**, nunca sobrescreve o touch.
* Câmera, `CPad`, `LocalPlayerKeys` e o envio de sincronização SA-MP continuam nos mesmos pontos de entrada de antes.
* Configurações existentes (`settings.json`) continuam válidas; o arquivo novo só é criado na primeira execução.

---

## 14. Como validar depois (quando o build for permitido)

```bash
# build (não executado nesta etapa)
./gradlew :app:assembleDebug     # ou assembleRelease
```

Roteiro manual sugerido em dispositivo:

1. **Teclado**: WASD + diagonais; Shift/Ctrl/Espaço; Q/E; 1–9; TAB; F/Enter; Y/N; H/G/C; F1–F12. Minimizar o app com uma tecla pressionada e voltar: nada deve ficar preso.
2. **Mouse**: mover = câmera sem "pulo" e sem acelerar com o FPS; clique esquerdo atira, direito mira; roda troca de arma; abrir o menu com F9 deve devolver o cursor do sistema.
3. **Gamepad**: USB e Bluetooth; sticks com deadzone; gatilhos com limiar; D-pad; desconectar o controle no meio do jogo (nada preso); reconectar.
4. **Menu**: abrir por F9, navegar com mouse/teclado/controle, alterar sensibilidade, salvar, reiniciar o app e confirmar a persistência em `SAMP/input_pc.json`.
5. **PT-BR**: launcher inteiro em português; trocar para English/中文 e voltar; confirmar que nenhuma tela do launcher mostra chinês no modo PT-BR.

---

## 15. Correção de compilação — `bass.h` (case-sensitivity)

**Sintoma relatado (build real):**

```
SAMPMOBILE/ClientSubsystems.cpp:10:10: fatal error: 'bass.h' file not found
SAMPMOBILE/Game/AudioStream.cpp:16:10: fatal error: 'bass.h' file not found
```

**Causa:** o header no repositório é `SAMPMOBILE/Deps/Bass/Bass.h` (B maiúsculo) e o include dir do alvo `bass` é `Deps/Bass`. Cinco arquivos escreviam `bass.h` (minúsculo). Em Windows/macOS (filesystem case-insensitive) isso resolve; em Linux/NDK (case-sensitive) falha. O próprio projeto já liga `-Wnonportable-include-path`, que aponta exatamente esse tipo de divergência.

**Correção aplicada (5 pontos, apenas o nome do include; nenhuma outra mudança):**

| Arquivo | Antes | Depois |
|---|---|---|
| `SAMPMOBILE/ClientSubsystems.cpp:10` | `#include <bass.h>` | `#include <Bass.h>` |
| `SAMPMOBILE/Game/AudioStream.cpp:16` | `#include <bass.h>` | `#include <Bass.h>` |
| `SAMPMOBILE/Voice/Record.h:4` | `#include <bass.h>` | `#include <Bass.h>` |
| `SAMPMOBILE/Voice/Playback.h:3` | `#include <bass.h>` | `#include <Bass.h>` |
| `SAMPMOBILE/Deps/Bass/bass.cpp:4` | `#include "bass.h"` | `#include "Bass.h"` |

`Voice/Channel.h`, `Voice/Effect.h`, `Voice/Playback.cpp`, `Voice/Record.cpp` já usavam `"../Deps/Bass/Bass.h"` com o case correto e foram mantidos como estavam.

**Auditoria de todos os `#include` do projeto:** script comparou cada include com o nome real do arquivo nos include dirs do CMake (`SAMPMOBILE`, `Deps/spdlog/include`, `Deps/Opus/include`, `Deps/7zip`, `Deps/Bass`, `Deps/Encoding/include`, `Deps/Imgui`, `Deps/Obfuscator`, `Deps/RakNet`, `Deps/Rapidjson`, `Deps/Unrar`, `GameSA/include`, `Memory/include`). Resultado: **nenhum outro caso de divergência de maiúsculas/minúsculas** em `*.cpp`/`*.h`/CMake do repositório. Os únicos outros "matches" do script eram falsos positivos (`link.h` e `stdint.h`, que vêm do próprio NDK/sistema).

**Verificação de fechamento de includes (pré-processador, não é build Android):** cada `*.cpp` dos alvos `SAMPMOBILE`, `GameSA`, `Memory` e `SocialClub` foi pré-processado (`g++ -std=c++20 -E` com os include dirs reais do CMake, `-D__ANDROID__`, `-D__aarch64__`, `-DVER_x32=false` e stubs de headers exclusivos do NDK: `jni.h`, `android/log.h`, `android/input.h`, `GLES2/gl2.h`, `EGL/egl.h`, `sys/system_properties.h`, `zlib.h`):

* `SAMPMOBILE` + `Deps/Bass/bass.cpp`: **149/149 OK, 0 falhas**
* `GameSA` + `Memory` + `SocialClub`: **13/13 OK, 0 falhas**

**Checagem de sintaxe real (`-fsyntax-only`) nos arquivos afetados, com as flags do CMake e `-Wall`:**

* `Deps/Bass/bass.cpp` → 0 erros
* `ClientSubsystems.cpp` → 0 erros
* `Game/AudioStream.cpp` → 0 erros (9 warnings `-Wreorder` pré-existentes em `GameSA/include/Core/Rect.h`, que o build oficial não habilita; não vêm desta alteração)

**Limite desta verificação:** não houve build Android (Gradle/NDK/`libGTASA.so`), conforme a instrução de não compilar. O que está provado aqui é que nenhum include do projeto fica sem arquivo e que os três TUs citados passam pela análise sintática completa do compilador com as flags equivalentes.
