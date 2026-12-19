# Elden Ring Daedalus Android

Port experimental de **Elden Ring para Android ARM64**, mantido por [Erick Mendes · Daedalus Emulator](https://github.com/erickmendes22). O app prepara os arquivos da sua cópia de PS4 no aparelho, traduz o código x86-64 com FEXCore e renderiza em Vulkan.

[Versões publicadas](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/releases) · [Compilações](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/actions/workflows/android.yml) · [Relatar problema](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/issues) · [Canal Daedalus Emulator](https://www.youtube.com/@daedalusemulator)

**[Notas da primeira versão · 0.1.0](RELEASE_NOTES_0.1.0.md)** · [Código exato da 0.1.0](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/tree/3bbb7afd4fd05100832bd035f1299a67ea8f5ea3) · [Build Android](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/actions/runs/50428832687)

## Antes de jogar

Você precisa de **Android 13 ou superior**, processador ARM64, GPU com Vulkan compatível e sua própria cópia de Elden Ring para PS4. O aplicativo não inclui jogo, atualização, DLC nem saves. O driver incluído é voltado a GPUs Adreno. A compatibilidade varia conforme a GPU e o driver.

1. Em **Início**, escolha a pasta do jogo ou abra **Instalar PKG → Jogo**. Conceda acesso aos arquivos quando solicitado.
2. Se quiser instalar uma atualização ou DLC, selecione primeiro o jogo base. Em **Instalar PKG**, escolha **Atualização** ou **DLC**. A extração ocorre diretamente no destino. A atualização substitui os arquivos correspondentes e o DLC fica em `addcont`. Se houver uma interrupção, selecione novamente o mesmo pacote e destino para tentar retomar.
3. Em **Patches**, comece com **720p**. Toque em **Jogar** e aguarde a preparação inicial. Para comparar o desempenho entre configurações, mantenha a mesma cena e o ZeroFG desligado.

### Versões e saves

O launcher reconhece **1.00 e 1.17** e os IDs `CUSA18581`, `CUSA18723`, `CUSA28527` e `CUSA28863`. O ID identifica o título. O app também confere o executável e os bytes esperados de cada patch. Um ID reconhecido, por si só, não garante compatibilidade com todas as revisões.

Em **Início → Saves**, use **Exportar saves (.zip)** antes de atualizar ou desinstalar. O ZIP inclui os perfis disponíveis da 1.00 e da 1.17, que ficam separados. **Importar saves (.zip)** valida o arquivo e faz uma cópia dos perfis atuais antes de substituir os incluídos no ZIP. A importação não converte um save entre versões.

O backup local também permite restaurar a cópia mais recente do perfil do usuário, incluindo configurações. As cópias ficam em `Documents/elden-ring-daedalus/saves-AAAAMMDD-HHMMSS`.

**Se o instalador recusar a atualização**, confira o campo `APP_VER` do pacote. Na 0.1.0, o instalador de PKG exige `01.00` para a base e `01.17` para a atualização. Uma pasta já instalada passa por uma verificação diferente. Por exemplo, o jogo pode indicar 1.17 mesmo quando o pacote traz `APP_VER 01.24`.

## Imagem e desempenho

| Opção | O que muda |
| --- | --- |
| Resolução interna | 1920×1080, **1280×720** por padrão, 960×540, 854×480 ou 640×360. |
| 60 FPS | Patch ativado por padrão. A taxa efetiva depende da cena, do aparelho, da temperatura e do driver. |
| Efeitos de imagem | Permite desativar separadamente profundidade de campo, brilho difuso (bloom), oclusão de ambiente (SSAO), marcas nas superfícies e sombras dinâmicas de objetos. Essas desativações são opcionais. |
| Densidade da grama | Padrão ou Reduzida. O limite passa de 4.096 para 2.048 instâncias no modo reduzido. |
| Driver Turnip | O APK inclui **Turnip V41 Elden Ring ER16 Profile G8**. Em Ajustes, selecione o driver, importe um ZIP ARM64, baixe alternativas ou remova um driver personalizado. Use apenas fontes confiáveis. |
| Idioma | Automático ou um dos 12 idiomas da interface. Alguns diagnósticos permanecem em inglês. |

## Durante a partida

Abra o menu pelo **botão na tela**, deslizando de qualquer borda lateral para dentro ou pressionando **L3 + R3**. Você pode retomar a partida, ajustar a imagem e os controles, exportar o último log, solicitar uma captura de GPU ou sair com confirmação.

### Tela cheia e ZeroFG

**Tela cheia** alterna entre preservar a proporção original e preencher a tela. A mudança é imediata e fica salva. A resolução interna continua sendo a escolhida em Patches.

**ZeroFG 1.3** começa desligado. Selecione **2×, 3× ou 4×** sem reiniciar. A apresentação pode ultrapassar 60 FPS em telas compatíveis, enquanto o jogo permanece limitado a 60 quadros reais por segundo. A interpolação usa até 540p e preserva a resolução dos quadros reais. Ela aumenta o trabalho da GPU e pode introduzir artefatos. Se o recurso estiver indisponível, o app continua exibindo os quadros reais.

### Como ler a HUD

- **Mínima** mostra os FPS. **Compacta** acrescenta GPU e CPU. **Completa** inclui tempo por quadro real, uso de CPU do app em núcleos equivalentes e RAM.
- Escolha um dos quatro cantos e ajuste o tamanho de 70% a 300%.
- Com geração ativa, **FPS 30 → 90** significa 30 quadros reais e 60 gerados por segundo. O segundo valor conta apresentações aceitas pelo Vulkan, excluindo repetições. A frequência física da tela pode ser diferente. Sem geração efetiva, a HUD exibe apenas os FPS reais.

### Personalizar os controles

Use um controle físico ou os dois analógicos virtuais. Em **Controles**, escolha **Desligado**, **Automático** ou **Ligado**. O modo automático esconde os comandos de toque quando há controle conectado. Você pode ajustar tamanho e opacidade.

Abra **Controles → Editar layout do controle** no painel da partida. Arraste um botão ou analógico para movê-lo. Mantenha o primeiro dedo sobre ele e use o segundo para ajustar o tamanho. A seta muda a barra de edição de lugar para liberar a área coberta.

Uma borda vermelha indica uma posição inválida. Soltar o controle nessa posição desfaz o movimento. Toque em **Aplicar** para salvar ou **Cancelar** para descartar. Os estilos Personalizado e Clássico guardam layouts independentes. O botão do menu permanece fixo. Para desfazer a personalização do estilo atual, use **Redefinir controles**.

### Diagnóstico

Use **Capturar quadro da GPU** durante a partida e **Exportar captura da GPU** nos ajustes avançados. Também há medições de CPU e envio de comandos, comparação A/B da GPU e uma opção experimental de cópias de instâncias exclusiva da 1.00. Deixe essas opções desligadas durante o uso normal.

## Créditos e origem do código

### Port para Android

- **[Erick Mendes · Daedalus Emulator](https://www.youtube.com/@daedalusemulator)** — integração específica de Elden Ring, suporte às versões do jogo, launcher, perfis de patches, controles, diagnósticos e otimizações de CPU e GPU. O [histórico anterior à migração](https://github.com/erickmendes22/uncharted-android/tree/elden-ring-daedalus-android) inclui a base compartilhada com [Spider-Man Daedalus](https://github.com/erickmendes22/uncharted-android/tree/spiderman-daedalus-android).
- **[revvv991/uncharted-android](https://github.com/revvv991/uncharted-android)** — base Android do projeto, preparação local, integração do runtime Bionic e processo de compilação.
- **[Supermedo/uncharted_pc](https://github.com/Supermedo/uncharted_pc)** — port nativo de origem, carregador de executáveis e implementações das bibliotecas de sistema do PS4.
- **[ducvd89/Bloodborne-Android](https://github.com/ducvd89/Bloodborne-Android)** — referências de gerenciamento de memória e desempenho em dispositivos móveis.
- **[RedVorteX-TV/Uncharted-arm](https://github.com/RedVorteX-TV/Uncharted-arm)** e **[spacepepperoni/uncharted_Linux](https://github.com/spacepepperoni/uncharted_Linux)** — integrações ARM e Android, correções de cache e regularidade na apresentação dos quadros.

### CPU, gráficos e compatibilidade

- **[FEX-Emu/FEX](https://github.com/FEX-Emu/FEX)** — FEXCore, responsável pela tradução dinâmica de x86-64 para ARM64.
- **[shadPS4](https://github.com/shadps4-emu/shadPS4)** — núcleo gráfico, recompilador de shaders e renderizador Vulkan. Consulte a [origem do código gráfico](gpu/VENDOR.txt).
- **[deadinside28/bloodborne_pc](https://github.com/deadinside28/bloodborne_pc)** — fundamentos do runtime e da integração gráfica herdados pelo port.
- **[Bachata S4 · zenithblue-oss/shadps4-arm64](https://github.com/zenithblue-oss/shadps4-arm64)** — referência para os patches de resolução.
- **[Mesa / Turnip](https://gitlab.freedesktop.org/mesa/mesa)** e **[libadrenotools](https://github.com/bylaws/libadrenotools)** — driver Vulkan para Adreno e carregamento de drivers pelo aplicativo.
- **[StevenMXZ](https://github.com/StevenMXZ/Adreno-Tools-Drivers)** — autoria indicada nos metadados do Turnip V41 Elden Ring ER16 Profile G8. O pacote vem de [WinlatorComponents](https://github.com/erickmendes22/WinlatorComponents/tree/b544627958412612254794fe2589a7f235ca178e). O gerenciador também consulta [K11MCH1](https://github.com/K11MCH1/AdrenoToolsDrivers) e [MrPurple666](https://github.com/MrPurple666/purple-turnip).
- **[ZeroFGLabs](https://github.com/ZeroFGLabs/ZeroFG/tree/f96473f90a7ba2e74ec79ab7419fe55b6d248c68)** — interpolação ZeroFG 1.3. A integração Vulkan e a correção de sincronização foram adaptadas do [port Android de The Last of Us Remastered](https://github.com/erickmendes22/tlou-remastered-android/tree/release/tlou-daedalus-030).
- **[Khronos](https://github.com/KhronosGroup/Vulkan-Headers), [GPUOpen](https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator) e [sirit](https://github.com/shadps4-emu/sirit)** — cabeçalhos Vulkan, alocação de memória gráfica e emissão de SPIR-V.

### Instalação, interface, entrada e mídia

- **[videobitva/orbis](https://github.com/videobitva/orbis/tree/13f1294a87a53d54f82feec56acbfd03f50667a9)** — ferramenta de extração de PKG, adaptada para Android pelo [script de compilação](android/scripts/build_pkg.sh).
- **[DejaVu Fonts](https://dejavu-fonts.github.io/)** — fonte do painel e da HUD.

- **[SDL3](https://github.com/libsdl-org/SDL)** — integração da janela, eventos de toque e controles físicos.
- **[Dear ImGui](https://github.com/ocornut/imgui)** — painel durante a partida, HUD e editor de controles.
- **[FFmpeg](https://ffmpeg.org/)** e **[LibAtrac9](https://github.com/Thealexbarney/LibAtrac9)** — componentes de mídia e decodificação de áudio ATRAC9.

A documentação do port para PC também reconhece **Mindro** e **[IFreemz](https://github.com/IFreemz/shadPS4-Bloodborne-DLSS-FSR)** pelo trabalho de referência na base gráfica. Os recursos de PC citados nessa documentação não estão necessariamente disponíveis no Android.

Agradecemos aos mantenedores, colaboradores e testadores dos projetos de origem. Consulte também os [créditos da base Android](README.uncharted.md) e a [documentação original do port para PC](README.uncharted_pc.md).

## Desenvolvimento e suporte

A versão 0.1.0 está na branch [`elden-ring-daedalus-android`](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/tree/elden-ring-daedalus-android). Para reproduzir a build, use o commit indicado no topo deste guia. O identificador do aplicativo é `com.daedalus.eldenring`. Consulte o [workflow do projeto](.github/workflows/android.yml) e o [script de compilação](android/scripts/build_all.sh).

Ao [abrir uma issue](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/issues/new), informe a versão do app e do jogo, modelo do aparelho, GPU, driver, resolução, patches ativos e passos para reproduzir. Em **Diagnóstico**, use **Exportar último log** e revise os dados pessoais antes de compartilhar. Não publique arquivos do jogo ou saves.

## Licenças e direitos

A 0.1.0 usa ZeroFG. A menção a LSFG nos avisos herdados da base Uncharted não descreve o gerador de quadros deste APK. Consulte as [licenças do ZeroFG](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/tree/3bbb7afd4fd05100832bd035f1299a67ea8f5ea3/licenses/ZeroFG).

[Licença do projeto](LICENSE) · [GNU GPL v3](LICENSE.GPL-3.0) · [Licenças dos componentes Android](android/LICENSES.md)

Elden Ring é um jogo da FromSoftware, publicado pela Bandai Namco Entertainment. Este projeto independente não tem vínculo oficial com FromSoftware, Bandai Namco Entertainment ou Sony Interactive Entertainment. As marcas e os conteúdos do jogo pertencem aos respectivos titulares.
