# Regressão de câmera/mouse/mira — causa, correção e verificação

**Projeto:** SA-MP Mobile (GTA:SA v2.10, arm64/arm32)
**Escopo desta etapa:** recuperar e preservar a jogabilidade de PC (câmera livre com mouse, mira orientada pela câmera, HUD touch oculto no modo hardware) **antes** de qualquer alteração gráfica. Nenhum APK foi compilado, por instrução explícita.

---

## 1. Sintoma reportado

Depois de uma atualização:

* o mouse deixou de mover a câmera;
* a mira deixou de acompanhar a câmera;
* o HUD touch continuava aparecendo com teclado/mouse conectados.

O sintoma apareceu **sem nenhuma mudança em `SAMP.java`, `GameInputArbiter.java`, `InputHooks.cpp`, `InputArbiter.cpp` ou `InputPc.cpp`** — a cadeia de captura/roteamento continuava idêntica. Isso apontou para o lado do consumo do delta, isto é, o código de câmera que roda por frame.

## 2. Cadeia investigada (arquivo por arquivo)

| Etapa | Arquivo | Situação encontrada |
|---|---|---|
| Captura Android | `SAMP.java` (`dispatchGenericMotionEvent`, `onTouchEvent`, `installPointerCapture`) | OK. `ACTION_HOVER_MOVE` chega em `onGenericMotionEvent`; com captura ativa os deltas relativos chegam em `setOnCapturedPointerListener`. Botão primário de mouse roteado para `onMouseButtonEvent`, não para o touch HUD. |
| Arbitragem | `GameInputArbiter.java` | OK. `onMouseMotion` calcula `dx/dy` de posições absolutas; `onCapturedPointerEvent` usa o delta relativo (`getX/getY`); scroll e botões tratados; `onWindowFocusLost`/`onActivityPause` limpam tudo. |
| JNI | `Java/Java.cpp` | OK. `onMouseMoveEvent/onMouseButtonEvent/onMouseScrollEvent` chamam `InputPc` diretamente; teclas de hardware entram na fila e são drenadas em `Java::processPendingInputs()` **antes** de `TouchHud::handleHardwareKey` (portanto `InputPc` sempre recebe o teclado). |
| Estado unificado | `InputPc.cpp` | OK. `onMouseMove` acumula em `State::mouseAccX/Y`; `consumeFrame` drena uma única vez, aplica sensibilidade/inversão e devolve `lookDX/lookDY`. Não há descarte por movimento do personagem. |
| Consumo | `UI/TouchHud/TouchHud.cpp` (`stepGameFrame`) | OK. `rawLookDX = frame.lookDeltaX + extDX + pcInput.lookDX`, convertido para unidades GTA em `g_frameLookVecX/Y` (clamp ±420). Movimento/strafe não tocam esses valores. |
| Query GTA | `TouchHud::queryWidgetTouched(WIDGET_LOOK)` + hooks `CTouchInterface_IsTouched` | OK. Devolve o vetor do frame; `g_frameLookNonZero` só é falso quando o delta é realmente 0. |
| Câmera | `Game/CameraAim.cpp` → `enforceFreePedCamera()` | **Defeito.** Ver seção 3. |
| Ajustes por frame | `Settings.cpp` → `applyDynamicCameraAndFreeCam()` | **Defeito secundário.** Ver seção 3. |
| Mira | `Game/CameraAim.cpp` → `syncLocalAimToCamera()` | OK, mas era inútil enquanto a câmera não girava. |

## 3. Causa raiz

`enforceFreePedCamera()` rodava **duas vezes por frame** (`TouchHud::stepGameFrame` antes do update da câmera e `LifecycleHooks` após `CGame::Process`) e, além de zerar `PEDCAM_SET[n*15+9]` (o `MaxBetaSpeed`, taxa de auto-centralização — que é a remoção correta), também fazia:

```cpp
cam.BetaSpeed = 0.0f;
cam.m_fBetaSpeedOverOneFrame = 0.0f;
```

Esses dois campos **não são** o clamp de auto-centralização: são o estado com que a câmera follow-ped **integra o delta de look do frame** (mouse, stick direito, touch). Zerá-los imediatamente antes de o motor processar a câmera equivale a jogar fora todo o delta do mouse a cada frame — exatamente o sintoma "o mouse não move mais a câmera", com o resto da cadeia intacto.

`Settings::applyDynamicCameraAndFreeCam()` tinha o mesmo problema de forma mais agressiva: com `m_freecam` ligado, zerava `BetaSpeed` das **três** câmeras e `m_bFixingBeta = false`, destruindo também o estado dos recentralizadores nativos (`SetCameraBehindPlayer`, entrada em veículo, troca de modo).

## 4. Correção aplicada

1. **`Game/CameraAim.cpp`** — `enforceFreePedCamera()` agora só escreve `PEDCAM_SET[i*15+9] = 0.0f` (as três presets de câmera a pé). `BetaSpeed`, `m_fBetaSpeedOverOneFrame` e `m_bFixingBeta` **não são mais tocados**; o comentário no código registra o motivo para evitar reintrodução.
2. **`Settings.cpp`** — removido o bloco `if (m_freecam) { ... BetaSpeed = 0; m_bFixingBeta = false; }`. `PEDCAM_SET` continua sempre 0 (câmera livre a pé incondicional) e `CARCAM_SET` continua sob o switch "Free Camera" (veículos), como antes.
3. **Nada mais foi alterado** na cadeia de input: o caminho mouse → `InputPc` → `WIDGET_LOOK` → `CCam` voltou a funcionar por não sofrer mais interferência.

## 5. Modo PC: HUD touch oculto, cursor e Esc

* `InputPc` agora detecta hardware: `g_mouseDetected` (primeiro movimento/clique de mouse), `g_keyboardDetected` (primeira tecla física) e `g_state.padConnected`. `isPcModeActive()` é verdadeiro quando o suporte teclado/mouse está ligado (`Settings::kmEnabled()` + `keyboard_mouse_enabled`) e algum hardware foi usado.
* `TouchHud::captureRenderSnapshot()` passou a exigir `!InputPc::isTouchHudSuppressed()`: no modo PC o HUD virtual **não é desenhado**, então os botões virtuais não podem capturar mouse/teclado/controle. O roteamento de toque continua ativo, de modo que um dedo real ainda joga.
* O comportamento é configurável: `hide_touch_hud_pc` em `SAMP/input_pc.json` (padrão `true`). Nada muda para quem joga só no touch e nunca conectou hardware.
* Cursor: `InputPc::wantsMouseCapture()` libera a captura quando um painel nativo está aberto (`g_externalPanelOpen`) ou o menu desktop está aberto. `SAMP.java` reaplica a política (`updatePointerCapture()`) também a cada evento capturado, para que a captura volte no primeiro movimento após fechar um overlay, sem depender de um hover.
* Esc: `TouchHud::handleHardwareKey` já chamava `InputArbiter::dismissTopNativeModal()`. A prioridade foi estendida (seção 8) para fechar primeiro o painel ENB, depois o menu desktop, HUD editor, scoreboard, CLEO, menu do servidor, editor de objetos, seleção e TextDraw.
* Perda de foco/pausa: `GameInputArbiter.onWindowFocusLost()` e `onActivityPause()` continuam chamando `clearHardwareInputState()` + `cancelAllNativeTouches()`; nenhuma tecla/gesto fica preso.

## 6. Mira e tiro

Sem alteração de projeto nesta etapa (o comportamento anterior foi preservado):

* `syncLocalAimToCamera()` escreve **somente** `ped->m_fAimingRotation` a partir de `cam.Front` (heading GTA `atan2(-Front.x, Front.y)`), apenas para o jogador local (`CurrentPlayerSlot() == 0`), fora de veículo, sem lock-on e fora de câmeras scoped.
* A tarefa nativa (`CTaskSimpleUseGun` / `PlayerControlZelda`) continua interpolando o corpo até essa rotação; o ped nunca devolve o heading para a câmera.
* O tiro usa o `CWeapon::FireInstantHit` nativo, com direção do motor — não há auto-aim nem lock-on artificial.
* Jogadores remotos não recebem orientação da câmera local (`Pad.cpp` preserva `m_fAimingRotation` remoto).
* `alignLocalPedToCameraOnAimInit()` nos hooks de `CCam::Process_AimWeapon` / `M16_1stPerson` / `Rocket` garante que entrar em mira já aponte para onde a câmera olha.

## 7. Testes executados

| Teste | Resultado |
|---|---|
| `tests/native/core/test_camera_aim_core.cpp` (15 cenários de câmera/mira em simulação, incluindo "andar/correr/strafe não gira a câmera" e "mira = Front da câmera") | **1348 checks, 0 falhas** |
| `tests/native/core/test_enb_core.cpp` (novo, inclui prioridade Esc e arbitragem de input do painel) | **503 checks, 0 falhas** |
| `-fsyntax-only` com stubs de NDK/JNI em `Game/CameraAim.cpp`, `Settings.cpp`, `UI/TouchHud/TouchHud.cpp`, `Game/Hooks/LifecycleHooks.cpp`, `UI/UI.cpp`, `InputArbiter.cpp`, `InputPc.cpp`, `Game/Enb/EnbSeries.cpp` | **0 erros, 0 avisos** |

## 8. Alterações de arquivos nesta etapa

| Arquivo | Alteração |
|---|---|
| `app/src/main/cpp/SAMPMOBILE/Game/CameraAim.cpp` | Não zera mais `BetaSpeed` / `m_fBetaSpeedOverOneFrame`; só `PEDCAM_SET` MaxBetaSpeed |
| `app/src/main/cpp/SAMPMOBILE/Settings.cpp` | Removido o bloco que zerava `BetaSpeed` e `m_bFixingBeta` com `freecam` |
| `app/src/main/cpp/SAMPMOBILE/InputPc.h` / `.cpp` | Detecção de hardware, `isPcModeActive`, `isTouchHudSuppressed`, `setExternalPanelOpen`, `hide_touch_hud_pc` |
| `app/src/main/cpp/SAMPMOBILE/UI/TouchHud/TouchHud.cpp` | HUD oculto no modo PC; F6 abre/fecha o painel ENB |
| `app/src/main/cpp/SAMPMOBILE/InputArbiterCore.h` | `kOverlayEnbPanel`, prioridade de Esc, alvo de Back |
| `app/src/main/cpp/SAMPMOBILE/InputArbiter.cpp` | Publica o painel ENB e o fecha no Esc/Back |
| `app/src/main/java/com/sampmobile/game/SAMP.java` | Reaplica a captura de ponteiro a cada evento capturado |

## 9. Pendências que exigem device (não executadas aqui)

Sem compilar APK, estes itens ficam para validação no aparelho: mouse movendo a câmera parado/andando/correndo/strafe/mirando/atirando; botão direito entrando em mira apontando para a câmera; tiro saindo na direção da câmera; HUD touch sumindo/voltando ao conectar/desconectar hardware; Esc liberando cursor e fechando na ordem correta; captura de ponteiro voltando após fechar menu/chat/CEF; ausência de tecla/gesto preso ao perder foco ou pausar.
