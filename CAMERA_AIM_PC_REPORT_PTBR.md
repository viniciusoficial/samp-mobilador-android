# Relatório — câmera totalmente livre e mira igual ao GTA:SA PC

Entrega referente ao prompt de refinamento "câmera totalmente livre e mira igual ao GTA:SA PC".
Nada foi compilado como APK nesta etapa, conforme solicitado. Todo o trabalho é de código + testes
puros de host + revisão estática.

---

## 1. O que foi preservado (obrigado pelo retorno)

Registro explícito do que **não** foi removido, reescrito do zero ou regredido:

- HUD novo (`UI/TouchHud/*`, renderer, editor, layout em `SAMP/hud_layout.json`) — intacto.
- Sistema de câmera que já funcionava: `TouchHudCore::FrameOutput::lookDeltaX/lookDeltaY`,
  `g_frameLookVecX/g_frameLookVecY`, `queryWidgetTouched(WIDGET_LOOK, ...)`, o caminho nativo
  touch/mouse para o `WIDGET_LOOK`, o orbit manual de aeronave (`CCam::Process_FollowCar_SA`) e as
  sensibilidades/inversão/primeira pessoa continuam exatamente onde estavam.
- Alinhamento de entrada de mira já existente (`alignLocalPedToCameraOnAimInit`,
  `Game/TouchCombat.cpp:34`, hooks de `CCam::Process_AimWeapon` / `M16_1stPerson` / `Rocket`).
- InputArbiter (menus/CEF/diálogos/teclado não roubam input), `InputPc` (teclado/mouse/gamepad),
  `Pad.cpp`, `InputHooks.cpp`, tradução PT-BR, menu desktop de configurações, touch, CLEO, CEF,
  TextDraw, scoreboard e menus.
- Auto-aim continua desligado (`Patches::registerRet("DisableAutoAim.*")`) — nada de lock-on foi
  adicionado para "simular" a mira.

---

## 2. Arquivos modificados / criados

Criados:

| Arquivo | Papel |
|---|---|
| `app/src/main/cpp/SAMPMOBILE/CameraAimCore.h` | núcleo puro (sem engine) da separação câmera / ped / mira + predicados e geometria. Testável no host. |
| `app/src/main/cpp/SAMPMOBILE/Game/CameraAim.h` | declaração da fachada de engine. |
| `app/src/main/cpp/SAMPMOBILE/Game/CameraAim.cpp` | aplicação no motor: invariante de câmera livre do ped e sincronização mira ← câmera + diagnóstico opcional. |
| `tests/native/core/test_camera_aim_core.cpp` | 13 grupos de testes puros cobrindo os 15 cenários pedidos. |
| `CAMERA_AIM_PC_REPORT_PTBR.md` | este relatório. |

Modificados:

| Arquivo | Mudança |
|---|---|
| `SAMPMOBILE/Settings.cpp` (`applyDynamicCameraAndFreeCam`, ~l.398-421) | `PEDCAM_SET[n].MaxBetaSpeed` passou a ser **sempre 0** (antes `m_freecam ? 0 : 0.08`). O `CARCAM_SET` continua controlado pela opção "Free Camera". |
| `SAMPMOBILE/UI/TouchHud/TouchHud.cpp` (l.775, l.857 e `getFrameLookUnits`) | chama `camera_aim::enforceFreePedCamera()` antes do update da câmera e `camera_aim::syncLocalAimToCamera()` logo após amostrar o heading da câmera; expõe as unidades de look do frame para o diagnóstico. |
| `SAMPMOBILE/UI/TouchHud/TouchHud.h` | declaração de `getFrameLookUnits`. |
| `SAMPMOBILE/Game/Hooks/LifecycleHooks.cpp` (l.492-493) | reaplica a invariante e resincroniza a mira **depois** de `CGame::Process`, quando a câmera do frame já foi calculada. |
| `tests/native/CMakeLists.txt` | registra `camera_aim_core`. |

Nenhum arquivo de Java, de tradução, de layout ou do HUD foi alterado. O `CMakeLists.txt` do módulo
não precisou de mudança: os GLOBs (`Game/*.cpp`, `Game/**/*.h`, `*.h`) capturam os arquivos novos.

---

## 3. Onde exatamente a câmera livre foi corrigida (a origem, não o sintoma)

**Origem real:** `PEDCAM_SET` é a tabela das três predefinições de câmera de ped do port mobile
(passada de 15 floats). A entrada `[n*15 + 9]` é o `MaxBetaSpeed`: a taxa máxima (rad/frame) com que
o motor *gira sozinho* o beta da câmera de perseguição em direção ao heading do ped. Ela estava em
`0.08` sempre que a opção "Free Camera" estava desligada — e ela vem desligada por padrão
(`ClientSettings.java`: `d.put("free_cam", false)`). A 60 FPS isso é ~4,8 rad/s: a câmera "acompanha"
o personagem ao andar, correr, fazer strafe e girar. Era esse o vínculo automático.

**Correção:**

1. `Settings.cpp:405-416` — `MaxBetaSpeed` dos três presets de ped agora é **sempre 0**:
   o motor não tem mais nenhuma taxa para girar a câmera em direção ao ped. A opção "Free Camera"
   continua existindo e continua controlando o `CARCAM_SET` (câmera de veículo), que não foi tocada.
2. `CameraAim.cpp:63` (`camera_aim::enforceFreePedCamera`) — reaplica a invariante por frame e,
   **apenas** na câmera ativa e **apenas** em modos de perseguição de ped (`MODE_FOLLOWPED`,
   `MODE_FOLLOW_PED_WITH_BIND`), zera `BetaSpeed` e `m_fBetaSpeedOverOneFrame`. Isso impede que um
   valor residual de um frame/mudança de modo devolva o controle ao ped.
   `m_bFixingBeta` **não** é tocado: é o estado de que os recentralizadores nativos dependem
   (`SetCameraBehindPlayer`, entrada em veículo, troca de modo) — e o prompt exige que o recenter
   explícito do GTA continue funcionando.

**Onde é chamado:**

- `TouchHud.cpp:775` — antes do update da câmera no frame lógico (`CTouchInterface::Clear`).
- `LifecycleHooks.cpp:492` — depois de `CGame::Process`, junto do `applyDynamicCameraAndFreeCam`
  que já existia.

Nada disso adiciona suavização, atraso ou correção automática; nada zera o delta do mouse quando o
personagem anda/corre/mira; e `queryWidgetTouched(WIDGET_LOOK)` continua respondendo
independentemente de WASD.

---

## 4. Onde exatamente a mira passou a usar o vetor da câmera

- `CameraAimCore.h:231` — `aimFromCamera(camFront)` devolve
  `heading = atan2(-Front.x, Front.y)` (a mesma convenção que `CCam::Process_AimWeapon` usa em
  `0x4a7138`) e `direction` = **o próprio vetor frontal da câmera normalizado**. Sem câmera
  paralela, sem seno/cosseno de variável desconectada do `CCamera` real.
- `CameraAim.cpp:98` (`camera_aim::syncLocalAimToCamera`) — cada frame, para o jogador **local**,
  **a pé**, **sem lock-on** e **com mira ativa** (`m_bFreeAiming` ou o latch do botão de mira),
  grava `ped->m_fAimingRotation = aim.heading` (`CameraAim.cpp:136`).
  A rotação do corpo continua sendo interpolada pela tarefa nativa, então a câmera nunca recebe o
  heading do ped de volta.
- `CameraAimCore.h:257` (`shouldSyncAimToCamera`) concentra as exclusões: jogador remoto, veículo,
  lock-on, câmeras scoped (sniper/RPG/câmera/M16 1ª pessoa) e ausência de mira.
- Entrada de mira: o alinhamento já existente (`TouchCombat.cpp:34`, hooks em `TouchCombat.cpp:295,
  301, 307`) continua sendo o que corrige o *snap* de `ResetStatics` (quando o motor jogaria a
  câmera para o heading antigo do ped). Ele foi mantido e agora é redundante com o sync contínuo,
  nunca conflitante (mesma fonte: `cam.Front`).

Chamadas: `TouchHud.cpp:857` (antes do processamento do frame) e `LifecycleHooks.cpp:493`
(depois da câmera do frame). O tiro em si continua saindo pelo `CWeapon::FireInstantHit` nativo
(`Game/BulletSync.cpp`), que usa o alvo/direção calculados pelo motor a partir dessa orientação —
nenhum cálculo de tiro foi duplicado ou substituído.

---

## 5. Separação câmera × ped × tiro

| Conceito | Quem escreve | Quem lê |
|---|---|---|
| Direção visual da câmera (yaw/pitch, `Front`) | mouse, stick direito, look do touch (via `WIDGET_LOOK`), recenter nativo explícito | `CCamera`/`CCam`, diagnóstico |
| Heading do corpo (`m_fCurrentRotation`) | eixos de caminhada (`CPad::GetPedWalkLeftRight/UpDown`) + tarefa nativa de ped | animação, sincronização SA-MP |
| Direção da mira/tiro (`m_fAimingRotation`) | `camera_aim::syncLocalAimToCamera` **a partir da câmera** (e o caminho nativo equivalente) | `CTaskSimpleUseGun`, `CWeapon::FireInstantHit`, sync de tiros |

Regras aplicadas:

- Movimento/strafe/corrida **não** entram na assinatura de `cam_aim::stepCamera` — não existe caminho
  de código em que o ped escreva na câmera.
- A câmera nunca é escrita a partir do heading do ped; o ped só é escrito a partir da câmera, e só
  enquanto mira.
- `CPad`/tarefas de rotação do ped não sobrescrevem yaw/pitch: os hooks existentes preservam
  `m_fAimingRotation` de peds remotos e o local segue a câmera, não o contrário.

---

## 6. Mapa do fluxo mouse / controle / touch até a câmera

```
Mouse (relativo, Java)  ─┐
Gamepad stick direito   ─┼─► InputPc::onMouseMove / onGamepadAxis
Touch look (região)     ─┘        │
                                  ▼
                     InputPc::consumeFrame(dt, ctx, overlay)
                       lookDX/lookDY já com sensibilidade,
                       inversão, deadzone e dt (independente de FPS)
                                  │
                                  ▼
        TouchHud::stepGameFrame   (1× por frame lógico, GameMain)
          rawLook = frame.lookDelta + extLook*sens + pcInput.look
          g_frameLookVec = clamp(rawLook * dpiNorm * kPixelToGtaLook)
                                  │
                                  ▼
        CTouchInterface::IsTouched_hooked(WIDGET_LOOK)  ──►  CCam::Process_FollowPed /
                                                              Process_AimWeapon / FollowCar_SA
                                  ▲                                     │
                                  │                                     ▼
        TouchHud::queryWidgetTouched(WIDGET_LOOK)             cam.Front (yaw/pitch)
                                                                        │
                                          camera_aim::syncLocalAimToCamera
                                                     │                  │
                                                     ▼                  ▼
                                          ped->m_fAimingRotation   diagnóstico opcional
                                                     │
                                                     ▼
                                     CTaskSimpleUseGun / CWeapon::FireInstantHit (tiro)
```

Em paralelo, `camera_aim::enforceFreePedCamera()` (chamado nos dois pontos do frame) garante que o
motor não tenha taxa (`MaxBetaSpeed` / `BetaSpeed`) para girar a câmera sozinho. Overlays
(`InputArbiter::shouldBypassExternalTouch`) continuam bloqueando o input — e, bloqueado, nenhum look
chega à câmera, sem estado preso (ver teste 12/13).

---

## 7. Testes

### 7.1 Testes puros (host, sem Android)

`tests/native/core/test_camera_aim_core.cpp` — cobre os 15 cenários do prompt:

1. câmera parada com W (120 frames, heading do ped mudando) — ok
2. câmera parada com A — ok
3. câmera parada com D — ok
4. câmera girando continuamente com W+A e W+D mantidos (só o look gira) — ok
5. personagem olhando para trás / câmera para frente — ok
6. abrir mira nessa situação: heading de mira = heading da câmera — ok
7. mover o mouse durante a mira: vetor de tiro acompanha a câmera — ok
8. correr + mirar — ok
9. strafe + atirar — ok
10. stick esquerdo + stick direito simultâneos — ok
11. alternar mouse/gamepad/touch sem acumular estado — ok
12. menu/chat/CEF/scoreboard/diálogo sem câmera ou botão preso — ok
13. perder foco/pausar/retomar sem delta ou tecla travada — ok
14. veículo, avião, sniper, RPG, câmera fotográfica sem regressão (classificação de modo + exclusões) — ok
15. jogadores remotos nunca recebem a orientação da câmera local — ok

Extra: ida-e-volta `heading ↔ front` em toda a esfera (63 headings × 9 pitches = 567 combinações), `aimFromCamera` sem yaw
utilizável (olhando reto para cima), `wrapPi`/`approachAngle`/`clampPitch`, caminho mais curto na
costura ±π.

Resultado real:

```
$ g++ -std=c++20 -O1 -Wall -Wextra -I tests/native -I app/src/main/cpp/SAMPMOBILE \
      tests/native/core/test_camera_aim_core.cpp -o /tmp/camtest/test_camera_aim_core
$ /tmp/camtest/test_camera_aim_core
1348 checks, 0 failed
```

(compilado com `-Wall -Wextra`, sem avisos no header nem no teste)

### 7.2 Revisão estática dos TUs de engine alterados

Pré-processamento + `-fsyntax-only` com as definições Android (`__ANDROID__`, `__aarch64__`,
`VER_x32=false`) e os include dirs reais do CMake:

| TU | Resultado |
|---|---|
| `Game/CameraAim.cpp` | 0 erros |
| `Settings.cpp` | 0 erros |
| `UI/TouchHud/TouchHud.cpp` | 0 erros |
| `Game/Hooks/LifecycleHooks.cpp` | 0 erros |

Nenhum `#if 0`, comentário, retorno falso ou `catch` genérico foi usado para mascarar nada.

### 7.3 Logs de diagnóstico (opcionais, desligados por padrão)

`camera_aim::syncLocalAimToCamera` loga, no máximo 4×/s, **somente** quando o diagnóstico está
ligado: `setDiagnosticsEnabled(true)` ou a opção "log input" do menu desktop (`InputPc::config().logInput`).
Linha emitida:

```
[camera] mode=4 camYaw=1.234 camPitch=0.012 front=(-0.94,0.33,0.01)
         pedHeading=3.100 aim=1 aimHeading=1.234 lookUnits=(12.0,0.0)
         lookActive=1 engineMovedCam=0
```

Cobre exatamente o pedido: heading do ped, yaw/pitch da câmera, vetor frontal, heading de mira,
look do frame e se o motor mexeu na câmera sem input (nesse caso `engineMovedCam=1` — o indicador a
observar no aparelho). Sem diagnóstico ligado o custo é uma leitura de `std::atomic` por frame.

---

## 8. Problemas encontrados e corrigidos

1. **Câmera "puxada" pelo personagem (a queixa principal).**
   Causa: `PEDCAM_SET[n].MaxBetaSpeed = 0.08` (recentragem automática do port mobile) sempre que
   "Free Camera" estava desligada, que é o padrão. Corrigido na origem (sempre 0) e reforçado por
   frame em `camera_aim::enforceFreePedCamera`.
2. **Mira para o lado em que o ped estava virado.**
   Causa: a câmera era girada em direção ao heading do ped no instante da mira (slew do beta), então
   a entrada de mira alinhava com um heading que já não era o do mouse. Com o beta livre, a mira
   passa a nascer do `cam.Front`; além disso, `syncLocalAimToCamera` reescreve
   `m_fAimingRotation` a partir da câmera todo frame de mira livre.
3. **Risco de o ped devolver o controle da câmera.**
   Tratado por construção: o pipeline puro não aceita heading/movimento como entrada, e a única
   escrita no ped (`m_fAimingRotation`) é condicionada a jogador local, a pé, sem lock-on, com mira
   ativa e câmera de ped/mira.
4. **Peds remotos.** O sync retorna imediatamente quando `CurrentPlayerSlot() != 0`; os hooks já
   existentes que preservam `m_fAimingRotation` remoto continuam iguais.
5. **Câmera de veículo/aeronave.** Nenhuma mudança: o módulo só age em modos de ped e o
   `CARCAM_SET` continua sob a opção "Free Camera"; o orbit manual de aeronave segue no hook
   `CCam::Process_FollowCar_SA`.

---

## 9. Pendências que só podem ser verificadas num aparelho Android com GTA:SA 2.10

Não compilado como APK nem executado em dispositivo nesta etapa (instrução explícita). Fica para a
validação no aparelho:

1. Build real (`./gradlew :app:assembleDebug`) com o NDK e o `libGTASA.so` 2.10 — o `CMakeLists.txt`
   do módulo captura `Game/CameraAim.cpp` automaticamente; nenhuma dependência nova foi adicionada.
2. Confirmar com o diagnóstico ligado que `engineMovedCam=0` enquanto se anda/corre/faz strafe com o
   mouse parado (é a prova direta de que nada gira a câmera sozinho).
3. Sensação de sensibilidade: o valor de `MaxBetaSpeed` = 0 não muda a sensibilidade do mouse/stick
   (ela vem de `MOB_MSX/MSY` + `InputPc`), mas só o aparelho mostra se o "feel" ficou igual ao PC.
4. Recenter explícito (entrar em veículo, troca de modo de câmera, `SetCameraBehindPlayer` por
   script) — deve continuar funcionando, já que `m_bFixingBeta` não é mais zerado.
5. Mira em 1ª pessoa (sniper/RPG/câmera/M16): o sync contínuo é desligado nesses modos de propósito;
   validar que a entrada de mira continua usando o alinhamento já existente.
6. Gamepad físico: stick direito durante strafe/mira e liberação em desconexão (o `InputPc` já
   libera tudo em `onGamepadConnection(false)`), incluindo deadzone/curva/inversão.
7. Veículo, avião, sniper, RPG e câmera fotográfica: regressão visual (o teste 14 cobre só a
   classificação de modos e as exclusões, não o comportamento do motor).
8. Jogadores remotos em servidor real: confirmar que a orientação deles continua vindo do sync do
   servidor e não da câmera local.
