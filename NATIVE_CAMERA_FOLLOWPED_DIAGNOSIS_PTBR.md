# Diagnóstico nativo — câmera a pé (CCam::Process_FollowPed*) — PT-BR

## 1. Função encontrada

Duas variantes relevantes em `libGTASA.so` (GTA:SA v2.10):

- `_ZN4CCam26Process_FollowPedWithMouseERK7CVectorfff` → `CCam::Process_FollowPedWithMouse(CVector const&, float, float, float)` — variante que integra o look (mouse/stick).
- `_ZN4CCam20Process_FollowPed_SAERK7CVectorfffb` → `CCam::Process_FollowPed_SA(CVector const&, float, float, float, bool)` — variante usada pelo `CCam::Process()` no mobile (auto-follow do personagem).

A função-alvo do hook é **`CCam::Process_FollowPed_SA`**, chamada em `CCam::Process()` em `0x49f7f0` (arm64) com `bInReverse = false` e o heading do personagem como `orient`.

## 2. Endereço ARM64

- `CCam::Process_FollowPed_SA`: `0x004a22b8` (tamanho 7152 bytes).
- `CCam::Process_FollowPedWithMouse`: `0x004a1894` (tamanho 2596 bytes).
- Chamador em `CCam::Process`: `0x0049f7f0` (BL para `0x4a22b8`).

## 3. Endereço ARM32

- `CCam::Process_FollowPed_SA`: `0x003c2da0` (tamanho 8304 bytes).
- `CCam::Process_FollowPedWithMouse`: `0x003c220c` (tamanho 2964 bytes).

## 4. Assinatura

`void CCam::Process_FollowPed_SA(const CVector& target, float orient, float speed, float speedVar, bool bInReverse)` (membro, `this` em x0/r0).

- `target`: posição alvo (ped).
- `orient`: heading do personagem (radianos) — alvo do slew de auto-follow.
- `speed` / `speedVar`: taxas de integração do look (mouse/stick/touch).
- `bInReverse`: flag de ré.

Convenção: AAPCS64 (arm64) / AAPCS (arm32, modo ARM). Floats em s0–s2, bool em registrador inteiro.

## 5. Motivo exato do auto-follow

Dentro de `Process_FollowPed_SA`, o yaw da câmera (`m_fTrueAlpha`) é slewado em direção a `orient` (heading do personagem) usando as taxas internas. Esse slew é o "auto-follow": ao andar/strafe, a câmera gira para acompanhar o personagem mesmo sem input de look.

O rollback anterior zerou `PEDCAM_SET[i*15+9]` (`MaxBetaSpeed`) para tentar parar esse slew, mas essa entrada também limita a taxa com que o delta de look é integrado — por isso o mouse parou de mover a câmera. A correção adequada é remover apenas o slew em direção ao heading do personagem, preservando `speed`/`speedVar`.

## 6. Onde o mouse é integrado

- `InputPc::onMouseMove` → `consumeFrame` → `lookDX/lookDY` → `TouchHud::stepGameFrame` → `g_frameLookVecX/Y` → `CTouchInterface_IsTouched(WIDGET_LOOK)` (hook em `TouchCombat.cpp`) → motor GTA alimenta `speed`/`speedVar` de `Process_FollowPed_SA`/`Process_FollowPedWithMouse`.
- Adicionalmente, `CPad::AimWeaponLeftRight/UpDown` alimentam o look em veículos (já destravado para aviões/helicópteros no projeto).
- O mouse NÃO é lido dentro de `Process_FollowPed_SA` via `orient`; `orient` é o heading do personagem, não o look.

## 7. Plano mínimo de implementação (implementado)

- Adicionar `SYM_FN(CCam_Process_FollowPed_SA, ...)` em `Game/Engine/Symbols.def` (Required), para ambas as ABIs (mesmo mangled name).
- Hook em `Game/TouchCombat.cpp` (junto aos demais hooks de CCam), registrando em `InstallTouchCombatHooks()` via `REG_HOOK(Boot, CCam_Process_FollowPed_SA, ...)`.
- No hook: somente nos modos `MODE_FOLLOWPED` / `MODE_FOLLOW_PED_WITH_BIND`, com ped alvo = jogador local, a pé, sem lock-on, sobrescrever `orient` pelo yaw atual da câmera (`m_fTrueAlpha`), de modo que o alvo do slew seja o próprio yaw atual (delta zero), sem tocar `BetaSpeed`, `m_bFixingBeta`, `m_fBetaSpeedOverOneFrame`, `PEDCAM_SET`, mira, colisão, distância, zoom, sniper/RPG, transições, `SetCameraBehindPlayer` explícito ou câmera de veículos.
- Flag reversível `g_disablePedAutoFollow` (default `true`) para desligar o comportamento sem recompilar (ajuste futuro).

## Limitações / não validado

- A equivalência numérica entre `orient` (heading do personagem, radianos) e `m_fTrueAlpha` (yaw da câmera) é uma **hipótese** que só pode ser confirmada em aparelho. Se as convenções diferirem por constante (ex.: π/2), a câmera pode ter um deslocamento inicial; nesse caso ajustar para `m_fTrueAlpha + offset` ou usar `m_fInitialPlayerOrientation`.
- Sem APK/build Android real neste ambiente: validação feita apenas por `-fsyntax-only` (host) do TU tocado (sem erros no código próprio; ruído de stdlib host filtrado).
- Comportamento on-device (mouse, touch, teclado, gamepad, colisão, distância, zoom, mira, sniper/RPG, transições, recenter explícito, veículos) **não foi testado** e deve ser validado no aparelho.
- `Process_FollowPedWithMouse` não foi hookado; se o build usar essa variante em algum caminho, o auto-follow pode persistir nesse caminho.
