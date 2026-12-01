> **STATUS (rollback):** o sistema ENB/NB Series descrito neste relatório foi **removido do caminho de execução** na etapa de rollback. Veja `ROLLBACK_ENB_CAMERA_REPORT_PTBR.md`. O texto abaixo permanece como histórico da implementação removida.

# ENB Series Mobile — arquitetura, passes, presets e painel F6

**Projeto:** SA-MP Mobile (GTA:SA v2.10, RenderWare + OpenGL ES 2, arm64/arm32)
**Estado:** implementado, sem compilar APK (instrução explícita). Este documento separa com clareza o que é **real e executável**, o que é **real mas depende de um contexto GL**, e o que **não é tecnicamente possível** neste motor — sem simulação.

---

## 1. Investigação obrigatória do renderizador

| Item | O que foi encontrado |
|---|---|
| RenderWare/OpenGL | RenderWare Mobile com backend OpenGL ES 2 (não há GLES3/ES3.1 garantido). Shaders seriam GLSL ES 1.00. |
| Fila de render | `CGame` renderiza via **WarDrum `RenderQueue`**: as chamadas GL são enfileiradas na GameMain thread e executadas por uma **GraphicsThread** dedicada. `RwCameraBeginUpdate`/`RwCameraEndUpdate` são pontos de submit; `addr::RwCameraEndUpdate_patch` (hook `Idle.RwCameraEndUpdate`) é o fim do frame, antes da troca de buffers. |
| Contexto GL na GameMain | **Não existe.** O código do próprio projeto registra isso em `Game/Hooks/Screenshot.cpp`: “GTA:SA Android v2.10 runs OpenGL ES on a dedicated GraphicsThread via WarDrum's RenderQueue. Calling raw glReadPixels() on GameMain has no bound EGL context”. O único caminho sancionado é `emu_*` (`emu_glReadPixels`, `emu_GammaSet`), que **enfileira e bloqueia** até a GraphicsThread responder. |
| Criação/troca de framebuffer | Não exposta. Não há símbolo exportado para FBO, `glBindFramebuffer`, `glUseProgram`, `glTexImage2D`, nem hook de pós-processamento existente. `Symbols.def` (626 símbolos verificados) só expõe `RQ_Command_rqSetAlphaTest` e `RenderQueue_Ctor` da fila. |
| `RwCamera`, raster, depth | `RwCamera`, `RwRaster`, `RwImage` e `RwTexture` são usáveis (o projeto já cria texturas por CPU em `CefBrowser.cpp` e no atlas de fonte). O **depth buffer não é legível**: `emu_glReadPixels` só lê cor. |
| Hooks de frame existentes | `Idle`, `Render2dStuff`, `RwCameraEndUpdate` (BL patch), `CGame::Process`, `CTouchInterface::Clear`. |
| Resolução/viewport | `sa::RsGlobal->screenWidth/Height` (resolução real do backbuffer), usada tanto pelo screenshot quanto pelo HUD. |
| Shaders/GLES no Android 15 | GLSL ES 1.00 é o piso comum; FBO é core no ES 2.0, mas **inutilizável a partir da GameMain** neste build. |
| `libGTASA.so` 2.10 | arm64 e arm32; offsets e símbolos já usados pelo projeto continuam válidos. |

**Conclusão técnica:** um pipeline de FBO + shaders emitido da GameMain thread não pode funcionar neste build (não há contexto). Para não “fingir ENB”, o sistema foi implementado como um pipeline de verdade com **captura real do framebuffer + passes reais + recomposição real dentro do frame**, que é o que o RenderQueue permite — e a arquitetura de passes é a mesma que um backend GPU usaria.

## 2. Onde o ENB entra no frame

Ponto escolhido: **início do hook `Render2dStuff`** (`Game/Hooks/LifecycleHooks.cpp`), que é exatamente o ponto que o screenshot “game only” usa (`ConsumePendingScreenshot(1)` imediatamente antes de `Render2dStuff()`).

```
[3D world renderizado no backbuffer]
        │
        ├─► ENB: capture → passes → composite  (aqui)
        │
[Render2dStuff: HUD GTA, radar, texto, crosshair]
[ImGui: touch HUD, chat, CEF, scoreboard, menus, painel F6/F9]
[RwCameraEndUpdate → swap]
```

Consequências diretas:

* o mundo 3D recebe os efeitos;
* **HUD GTA, HUD touch, chat, CEF, scoreboard, TextDraw e menu nunca recebem** bloom/tonemap/grade/blur;
* nada é aplicado em telas de loading/pausa (o `presentFrame` sai cedo sem player ped ou com `Game::IsGamePaused()`);
* o painel F6 é desenhado depois, portanto nunca é afetado pelos próprios efeitos.

## 3. Arquitetura

```
Game/Enb/EnbCore.h        núcleo puro (sem engine): Params, limites, presets, INI,
                          plano de passes, modelo do painel, curvas de cor
Game/Enb/EnbSeries.h/.cpp fachada de engine: captura, buffers, passes, raster RW,
                          composição 2D, painel F6, persistência
tests/native/core/test_enb_core.cpp   testes host-side do núcleo
enbseries/presets/*.ini               presets de exemplo (distribuição)
```

O diretório `Game/Enb/` é capturado pelo glob existente (`Game/**/*.cpp` / `Game/**/*.h`) — **o `CMakeLists.txt` do módulo não foi alterado**.

## 4. Passes implementados (ordem real)

A ordem é produzida por `enb::buildPassPlan()` e testada (`testPassOrder`), de modo que nenhuma mudança futura pode colocar grade antes do bloom ou o composite no meio.

| # | Passe | O que faz de verdade |
|---|---|---|
| 1 | `capture` | `emu_glReadPixels` do backbuffer real (RGBA8), via GraphicsThread |
| 2 | `downsample` | redução para a resolução interna (box average) + flip vertical (GL é bottom-up) |
| 3 | `bright-pass` | extração de altas luzes com **knee suave** (`enb::brightWeight`) em meia resolução |
| 4-5 | `blur-h` / `blur-v` | box blur separável (3 passadas ≈ gaussiana), 1–3 iterações conforme `bloom_quality` |
| 6 | `bloom-resolve` | soma do bloom ao buffer de cena com intensidade do preset |
| 7 | `color-grade` | LUT de 256 níveis com **exposição + tonemap (linear/Reinhard/ACES) + gamma**, depois brilho, contraste, saturação e ganhos de temperatura/matiz |
| 8 | `sharpen` | unsharp mask contra a média dos 4 vizinhos |
| 9 | `fxaa` | AA por luminância (mistura nas bordas com 4 diagonais) |
| 10 | `motion-blur` | mistura temporal com o frame anterior, modulada pelo **delta real de yaw/pitch da câmera ativa** |
| 11 | `vignette` | queda radial nas bordas |
| 12 | `cinematic-bars` | letterbox 2.39:1 |
| 13 | `composite` | textura `RwRaster` + quad fullscreen via `RwIm2DRenderPrimitive` (ordenado com o resto da fila) |

Cada efeito é ativável/desativável individualmente no painel e no INI; com todos desligados o plano cai para `capture → color-grade → composite` (testado).

### Efeitos declarados e **não** executáveis aqui (sem simulação)

| Efeito | Motivo técnico | O que o sistema faz |
|---|---|---|
| SSAO / HBAO | exige depth buffer; `emu_glReadPixels` só expõe cor e não há FBO acessível | campos existem no INI/painel, `sanitize()` força `false`, o painel mostra “indisponível” com o motivo |
| Depth of field | mesma dependência de depth | idem |
| Sombras/iluminação adicionais | substituiria o sistema nativo sem dados suficientes | não implementado; declarado |
| Screen-space reflections | exige depth/normal e estágio de shader | não implementado; declarado |
| Água/reflexo/céu por material | exige shader por material (RenderWare fixo) | não implementado; declarado |

Esses itens **não** são aproximados por escurecimento de tela ou filtro azul — ficam visivelmente desligados e explicados no painel e neste relatório.

## 5. Presets e configuração

```
<SAMP>/enbseries/enbseries.ini        estado atual (todos os parâmetros + preset ativo)
<SAMP>/enbseries/presets/<nome>.ini   presets
<SAMP>/enbseries/shaders/             criado para shaders externos futuros
<SAMP>/enbseries/textures/            LUTs/texturas futuras
```

* Criados automaticamente no primeiro frame com `gameDir` válido.
* Os 6 presets internos (`default`, `cinematic`, `performance`, `night`, `roleplay`, `pclike`) são gravados **somente se o arquivo não existir** — preset editado pelo usuário nunca é sobrescrito.
* Ao salvar, o arquivo existente é copiado para `<nome>.ini.bak` antes da escrita atômica (`.tmp` + `rename`).
* Parser tolerante: `;`/`#` comentários, `[seções]` ignoradas, chaves desconhecidas ignoradas (relatadas no log), valores inválidos mantêm o padrão, valores numéricos fora da faixa são **clampados**, e `sanitize()` é idempotente. Um arquivo parcial mantém o restante nos padrões.
* Chaves aceitas: `enabled`, `apply_world_only`, `quality`, `resolution_scale`, `gpu_budget_ms`, `exposure`, `gamma`, `tonemap`, `brightness`, `contrast`, `saturation`, `temperature`, `tint`, `bloom`, `bloom_intensity`, `bloom_threshold`, `bloom_radius`, `bloom_quality`, `sharpen`, `sharpen_strength`, `fxaa`, `vignette`, `vignette_strength`, `cinematic_bars`, `motion_blur`, `motion_blur_strength`, `ssao*`, `dof*`, `shadows`, `water`, `reflections` (declarados), `preset`.
* `gpu_budget_ms` (0–16 ms, 0 = desligado) é um orçamento **executado**: quando o custo medido fica acima por mais de 2 s, o pipeline reduz a escala interna um passo (0.05, mínimo 0.40) e registra no log — proteção de FPS real, aplicada por medição.
* Não há limitador artificial de FPS: a taxa de quadros continua sendo a do motor (VSync/configuração do jogo). O painel mostra o FPS real medido, não um valor inventado.
* Exemplos prontos para copiar: `enbseries/presets/` na raiz do projeto (gerados pelo próprio `serializeIni`, então idênticos ao que o jogo escreve).

## 6. Painel F6

* **F6** abre/fecha o painel (só quando chat/CEF/campo de texto não têm o teclado; `T` continua abrindo o chat). O painel pode ser escondido sem desligar o ENB — o estado do ENB é independente do painel.
* Métricas medidas no rodapé a cada frame: **FPS**, custo do pós em ms, memória dos buffers em MB, quantidade de passes e resolução interna.
* **Modo diagnóstico** (aba GERAL) abre um segundo quadro com os passes **na ordem real de execução** e o tempo medido de cada estágio (captura, downsample, bloom, compose, composite). É medição, não estimativa: os grupos fundidos aparecem como um único estágio.
* **Esc** fecha primeiro o painel ENB (`kOverlayEnbPanel` tem prioridade máxima em `input_arbiter::resolveTopBackTarget`), depois menu desktop, HUD editor, scoreboard, CLEO, menu do servidor, editor de objetos, seleção, TextDraw.
* Ao abrir: `InputPc::setExternalPanelOpen(true)` → gameplay congelado, teclas/gestos limpos, **cursor liberado** (`wantsMouseCapture()` falso). Ao fechar: estado limpo e captura volta no próximo movimento/tecla.
* Mouse: cursor desenhado, clique em linha, arraste nos sliders (mesmo modelo do menu F9). Teclado/controle: setas/WASD navegam, esquerda/direita ajustam, Enter alterna.
* Abas: **GERAL** (ligado/desligado, mundo 3D, qualidade, escala, orçamento de GPU, motion blur, comparar, diagnóstico, presets, salvar, salvar como novo, recarregar, restaurar), **COR** (exposição, gamma, tonemap, brilho, contraste, saturação, temperatura, matiz, vinheta, barras), **BLOOM/AA** (bloom + threshold/raio/iterações, sharpen, AA), **EFEITOS** (SSAO/DoF/sombras extras/água/reflexos declarados, cada um com o motivo real de indisponibilidade).
* Cabeçalho mostra preset, backend ativo, custo em ms; rodapé mostra estado (ENB ativo/desligado/comparando) e o atalho de cada controle.
* “Comparar antes/depois” desliga a captura/processamento enquanto ativo: o frame é o original, sem overlay falso.
* Alterações valem no frame seguinte, sem reiniciar o jogo nem recarregar a cidade. Nenhum parâmetro inválido pode travar: tudo passa por `sanitize()`.

## 7. Performance, buffers e segurança

* Buffers (`g_raw`, `g_scene`, `g_bright`, `g_blurTmp`, `g_out`, `g_prev`) são realocados **apenas** quando a resolução interna muda — nenhuma alocação por frame.
* Resolução interna = `resolution_scale × escala de qualidade` (0.70/0.90/1.00), mínimo 160×90 e nunca maior que o backbuffer; o upscale final é feito pela filtragem linear do próprio RenderWare.
* LUT de tone mapping reconstruída por frame (256 `pow`), custo desprezível frente ao loop de pixels.
* `RwRaster`/`RwTexture` recriados só em mudança de tamanho (rotação/resolução) e destruídos em `shutdown()`; nenhuma textura é recriada por frame.
* A captura é **bloqueante** (a GraphicsThread precisa terminar o frame) — é o custo dominante e está documentado como tal. Se a captura falhar, o ENB se desliga permanentemente e loga um aviso, em vez de arriscar estado inválido.
* Estado RenderWare é restaurado após o composite (texture raster = 0, `TEXTUREADDRESS` volta para `WRAP`, blend/alpha restaurados), porque o motor aplica esse estado global a todas as texturas 3D no frame seguinte.
* Nenhuma leitura de disco no caminho de render: config/presets são lidos no `initialize()` e ao trocar preset; gravação só em ação do painel.
* **Desligado por padrão** (`enabled=false`): instalação limpa não altera um único pixel até o jogador ativar em F6.

## 8. Compatibilidade

* arm64 e arm32 (código sem intrinsics; `VER_x32` respeitado onde relevante).
* Android 15: usa apenas `emu_glReadPixels` e RenderWare 2D — nada de APIs novas de plataforma.
* Não interfere em SA-MP sync, CLEO, Lua/Monet, AML, JPatch, ModLoader, CEF: o ENB só lê o backbuffer e desenha um quad antes do HUD; o estado RW é restaurado.
* Mods de textura/veículo/mapa/objeto continuam válidos: o pipeline opera no framebuffer final do mundo, não em materiais.
* Se o backend não estiver disponível (`emu_glReadPixels` ausente), `isEnabled()` é falso e o jogo renderiza nativamente.

## 9. Testes executados

| Teste | Resultado |
|---|---|
| `tests/native/core/test_enb_core.cpp` — parser, chaves desconhecidas, arquivo parcial, valores inválidos, limites de todos os parâmetros, `sanitize` idempotente, nome de preset seguro para filesystem, round-trip INI, preset inválido → defaults, presets internos válidos, ciclo de presets, ordem dos passes, backend nulo, efeitos individuais, iterações de bloom, overflow do plano, escala de resolução, SSAO/DoF declarados não suportados, painel (toggle/tabs/linhas), nudge com limites, prioridade Esc e não-bloqueio de input do painel, curvas de tom/brilho/vignette, nomes de “salvar como”, clamp do orçamento de GPU, sombras/água/reflexos nunca ativáveis, itens de diagnóstico no painel | **545 checks, 0 falhas** |
| `tests/native/core/test_camera_aim_core.cpp` (regressão de câmera/mira) | **1348 checks, 0 falhas** |
| `-fsyntax-only` (stubs NDK/JNI) em `Game/Enb/EnbSeries.cpp`, `Game/CameraAim.cpp`, `Settings.cpp`, `UI/TouchHud/TouchHud.cpp`, `Game/Hooks/LifecycleHooks.cpp`, `UI/UI.cpp`, `InputArbiter.cpp`, `InputPc.cpp` | **0 erros, 0 avisos** |

Não foi possível rodar `./gradlew :app:assembleDebug` nem testar em aparelho (sem Android SDK/JDK neste ambiente e por instrução de não gerar APK).

## 10. Limitações e pendências de device

1. **Sem FBO/GLSL neste build.** O pipeline usa captura + passes na CPU + composite RenderWare. É processamento real do frame, não overlay, mas o custo é maior que um pós-processamento em GPU e a latitude é LDR (8 bits): exposição/tonemap operam com rolloff sobre LDR, não HDR verdadeiro.
2. SSAO/HBAO, DoF, SSR, sombras extras e água/reflexos por material permanecem indisponíveis (sem depth/shader por material) e são reportados como tal — inclusive nos campos `shadows`, `water` e `reflections`, que existem no INI mas são sempre forçados a `false` pelo `sanitize()`.
3. Validar em device: FPS com cada preset (especialmente `pclike` em 1080p), ausência de artefato ao girar a tela/recriar a surface, HUD intacto, alternância comparar antes/depois, persistência dos presets, Esc devolvendo o cursor, e convivência com CLEO/ModLoader/CEF.
4. Se um device reportar frame preto/instável com o ENB ligado, o caminho de recuperação é desligar em F6 (ou `enabled=false` no INI) — o jogo nunca depende do ENB para renderizar.

## 11. Instruções de uso

1. Entre no jogo (o ENB cria `SAMP/enbseries/` no primeiro frame).
2. Pressione **F6**. O painel abre com o cursor liberado.
3. Aba **GERAL** → “ENB ligado” = LIGADO. Escolha um preset com “Preset anterior/próximo”.
4. Ajuste em **COR** / **BLOOM-AA** com o mouse (arraste) ou teclado (esquerdas/direitas).
5. “Salvar preset” grava `SAMP/enbseries/presets/<nome>.ini` (com `.bak` do anterior); **“Salvar como novo preset”** cria `custom_1`, `custom_2`, … no primeiro nome livre, sem sobrescrever nada; “Restaurar padrão” volta aos valores de fábrica; “Recarregar preset” relê o disco.
6. **Esc** fecha o painel (e devolve o cursor ao jogo); **F6** esconde/mostra sem desligar o ENB.
7. Para desligar tudo: aba GERAL → “ENB ligado” = DESLIGADO (persistido em `enbseries.ini`).

## 12. Arquivos novos/alterados (esta etapa)

**Novos**

* `app/src/main/cpp/SAMPMOBILE/Game/Enb/EnbCore.h`
* `app/src/main/cpp/SAMPMOBILE/Game/Enb/EnbSeries.h`
* `app/src/main/cpp/SAMPMOBILE/Game/Enb/EnbSeries.cpp`
* `tests/native/core/test_enb_core.cpp`
* `enbseries/presets/{default,cinematic,performance,night,roleplay,pclike}.ini`

**Alterados**

* `app/src/main/cpp/SAMPMOBILE/Game/Hooks/LifecycleHooks.cpp` (chamada do ENB no início de `Render2dStuff`)
* `app/src/main/cpp/SAMPMOBILE/UI/UI.cpp` (`EnbSeries::renderPanel`)
* `app/src/main/cpp/SAMPMOBILE/InputArbiterCore.h`, `InputArbiter.cpp` (`kOverlayEnbPanel`, prioridade Esc/Back)
* `app/src/main/cpp/SAMPMOBILE/InputPc.h/.cpp` (painel externo, modo PC, `hide_touch_hud_pc`)
* `app/src/main/cpp/SAMPMOBILE/UI/TouchHud/TouchHud.cpp` (F6, HUD oculto em modo PC)
* `tests/native/CMakeLists.txt` (registro de `enb_core`)
