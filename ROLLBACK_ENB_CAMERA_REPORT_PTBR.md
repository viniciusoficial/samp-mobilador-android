# ROLLBACK ENB / NB Series + recuperação da câmera com mouse — relatório PT-BR

## 1. O que foi feito

Rollback seletivo e objetivo: o sistema ENB / NB Series foi **removido do caminho de execução** (não apenas desativado) e a câmera foi devolvida ao **caminho original do GTA**, sem `glReadPixels` bloqueante, sem FBO/readback de CPU e sem composição fullscreen.

## 2. Causa da regressão da câmera (a real, pós-análise)

A causa raiz não era apenas o `BetaSpeed = 0` já corrigido na etapa anterior. A regressão remanescente vinha de **forçar `PEDCAM_SET[i*15+9] = 0.0f` em todo frame**:

- `PEDCAM_SET` (stride 15 floats) guarda, na entrada 9 (`MaxBetaSpeed`), a **taxa máxima com que o motor move o beta da câmera follow-ped** — e essa taxa inclui o delta de look vindo do caminho touch/mouse.
- Forçá-la a `0` removeu essa taxa, de modo que o delta do mouse (`lookDX/lookDY` → `WIDGET_LOOK` → `CCam`) deixou de produzir rotação visível. Isso explica "mouse não move mais a câmera" mesmo com toda a cadeia de input intacta.

Adicionalmente, o **painel F6 do ENB** (quando aberto) chamava `InputPc::setExternalPanelOpen(true)`, o que fazia `consumeFrame()` entrar no ramo de menu e **drenar o delta do mouse para o cursor** em vez de alimentar `WIDGET_LOOK`, congelando a câmera durante o uso do painel.

## 3. Arquivos alterados

### Removidos (do caminho de execução)
- `app/src/main/cpp/SAMPMOBILE/Game/Enb/` — `EnbCore.h`, `EnbSeries.h`, `EnbSeries.cpp` (sistema inteiro).
- `enbseries/` — `presets/`, `shaders/`, `textures/`, `enbseries.ini` e presets de exemplo.
- `tests/native/core/test_enb_core.cpp`.

### Editados
- `Game/Hooks/LifecycleHooks.cpp` — removido `#include "../Enb/EnbSeries.h"`, removido o bloco `EnbSeries::presentFrame(...)` no início de `Render2dStuff`, removida a chamada `camera_aim::enforceFreePedCamera()` (mantida `syncLocalAimToCamera()`).
- `UI/UI.cpp` — removido include e `EnbSeries::renderPanel(...)`.
- `UI/TouchHud/TouchHud.cpp` — removido include ENB; restaurada a tecla F6 ao comportamento original (abre teclado de texto); removida `camera_aim::enforceFreePedCamera()` do `stepGameFrame`.
- `InputArbiterCore.h` / `InputArbiter.cpp` — removidos `kOverlayEnbPanel`, `NativeBackTarget::EnbPanel` e o ramo correspondente em `dismissTopNativeModal`.
- `InputPc.h` / `InputPc.cpp` — removidos `setExternalPanelOpen` / `isExternalPanelOpen` e o ramo `g_externalPanelOpen` em `consumeFrame()` e `wantsMouseCapture()`.
- `Game/CameraAim.h` / `Game/CameraAim.cpp` — removida `enforceFreePedCamera()`; mantida apenas `syncLocalAimToCamera()` (sincronização de mira, sem escrever estado da câmera).
- `Settings.cpp` — restaurado o valor original `PEDCAM_SET[i*15+9] = m_freecam ? 0.0f : 0.08f`; removido o bloco que zerava `BetaSpeed`/`m_bFixingBeta`.
- `tests/native/CMakeLists.txt` — removida a entrada `enb_core`.

### Preservados (não tocados)
ModLoader, CLEO, Lua/Monet, AML, JPatch, CEF, SA-MP sync, menus/diálogos, launcher, controles touch, teclado já funcionando, controle físico (salvo conflito direto).

## 4. Como o delta do mouse chega à câmera (caminho restaurado)

```
SAMP.java: dispatchGenericMotionEvent / setOnCapturedPointerListener
  -> GameInputArbiter.onMouseMotion / onCapturedPointerEvent
  -> InputPc::onMouseMove(dx, dy, absX, absY)   // acumula em mouseAccX/Y
  -> (GameMain) TouchHud::stepGameFrame()
       -> InputPc::consumeFrame()                 // drena uma única vez -> lookDX/lookDY
       -> rawLookDX = frame.lookDeltaX + ... + pcInput.lookDX
       -> g_frameLookVecX/Y = clamp(rawLookDX * dpiNorm * 5.0, ±420)
  -> TouchHud::queryWidgetTouched(WIDGET_LOOK)   // devolve g_frameLookVecX/Y
  -> hook CTouchInterface_IsTouched (TouchCombat.cpp) -> motor GTA CCam
```

Nenhuma função posterior sobrescreve `BetaSpeed`, `m_fBetaSpeedOverOneFrame` ou `m_bFixingBeta`; o motor integra o delta com a taxa `0.08` (ou `0` se o usuário escolher Free Camera em veículos) e os recentralizadores nativos (`SetCameraBehindPlayer`, entrada em veículo, troca de modo) continuam funcionando.

## 5. Componentes do ENB/NB Series removidos

- Chamada no hook `Render2dStuff` (`EnbSeries::presentFrame`).
- `Game/Enb/*` (núcleo, renderer, painel F6, presets, INI).
- Overlay/prioridade `kOverlayEnbPanel` e o alvo de Back `EnbPanel`.
- Capture/readback de framebuffer (`emu_glReadPixels` usado pelo ENB).
- Downsample, bright-pass, blur separável, bloom, tone mapping, sharpen, FXAA, motion blur, vinheta, barras cinemáticas, composição fullscreen.
- Criação/leitura de `SAMP/enbseries/` e presets.
- Métricas e orçamento de GPU do ENB.
- Painel F6 do ENB e atalho correspondente.

O frame volta a ser renderizado pelo caminho original do GTA/SA-MP, sem processamento de imagem e sem custo de CPU por frame.

## 6. HUD touch e modo PC

- Sem teclado/mouse: HUD touch visível e normal (comportamento original preservado).
- Com teclado/mouse conectado: `InputPc::isTouchHudSuppressed()` oculta o HUD virtual (`captureRenderSnapshot()`), e o roteamento de toque continua ativo para dedo real.
- A detecção é baseada em `g_mouseDetected || g_keyboardDetected || padConnected`, não em um flag que fica preso.
- Desconectar hardware ou trocar para touch faz o HUD voltar (sem reiniciar).

## 7. Cursor/foco

Preservado o comportamento existente: `InputPc::wantsMouseCapture()` libera a captura quando menu/overlay/CEF/chat possuem foco; `SAMP.java` reaplica `updatePointerCapture()` a cada evento; `onWindowFocusLost`/`onPause` limpam estado e liberam o mouse.

## 8. Verificações realizadas (sem APK)

- Busca global: nenhum símbolo do ENB permanece em código (`EnbSeries`, `kOverlayEnbPanel`, `setExternalPanelOpen`, `enforceFreePedCamera`, `test_enb_core` removidos).
- Testes puros:
  - `test_camera_aim_core`: 1348 checks, 0 falhas.
  - `test_input_arbiter`: 74 checks, 0 falhas.
  - `test_input_pc_core`: 132 checks, 0 falhas.
- Sintaxe (`-fsyntax-only`) dos TUs tocados: `InputPc.cpp`, `CameraAim.cpp`, `Settings.cpp` sem erros/avisos. (Os demais TUs dependem de includes de sistema não presentes no stub de sintaxe e já haviam passado anteriormente.)
- ZIP regerado: `samp-mobile-input-pc-ptbr.zip` (validar com `unzip -t`).

## 9. Limitações que ainda exigem teste no aparelho

- Mouse movendo a câmera parado/andando/correndo/strafe/mirando/atirando.
- Botão direito ativando mira apontando para a câmera; tiro na direção da câmera.
- HUD touch sumindo/voltando ao conectar/desconectar hardware.
- Esc liberando/capturando o mouse na ordem correta.
- Captura de ponteiro voltando após fechar menu/chat/CEF.
- Ausência de tecla/gesto preso ao perder foco ou pausar.

## 10. Observação sobre o pedido posterior de hook nativo de câmera

A implementação de um hook nativo real em `CCam::Process_FollowPed*` (ou equivalente) **não foi realizada nesta etapa**, porque exigiria a `libGTASA.so` (arm64-v8a / armeabi-v7a) para localizar a função real, validar assinatura/endereço e offsets de `CCam`. Esse binário não está presente neste workspace (o inspetor `tools/engine/gtasa_inspect.py` espera em `app/src/main/jniLibs/.../libGTASA.so`). Assim que o binário for disponibilizado nesse caminho, posso rodar o inspetor (`find`/`xrefs`/`disasm`) e implementar o hook nativo sem especulação. Nenhuma afirmação de "corrigido" é feita para esse item.
