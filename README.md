# Elden Ring Daedalus Android

Port experimental de **Elden Ring para Android ARM64**, mantido por [Erick Mendes · Daedalus Emulator](https://github.com/erickmendes22). O app prepara os arquivos da sua cópia de PS4 no aparelho, traduz o código x86-64 com FEXCore e renderiza em Vulkan.

[Versões publicadas](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/releases) · [Compilações](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/actions/workflows/android.yml) · [Relatar problema](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/issues) · [Canal Daedalus Emulator](https://www.youtube.com/@daedalusemulator)

## Primeira partida

1. Em **Início**, selecione a pasta do jogo ou instale o PKG do jogo base. Em **Instalar PKG**, escolha Jogo, Atualização ou DLC.
2. Em **Patches**, escolha a resolução interna. Comece com **720p** e mantenha os efeitos originais para ter uma referência de desempenho.
3. Toque em **Jogar** e aguarde a preparação inicial. Durante a partida, abra o painel pelo botão de menu, deslizando de uma das bordas laterais para dentro ou pressionando **L3 + R3**.

O projeto não distribui o jogo, atualizações, DLCs ou saves. Use seus próprios arquivos. O port está em desenvolvimento e os recursos da branch podem ainda não estar no último APK publicado.

## Compatibilidade e ajustes

| Recurso | Como funciona |
| --- | --- |
| Versões | Jogo base 1.00 e atualização 1.17. O launcher reconhece CUSA18581, CUSA18723, CUSA28527 e CUSA28863. Os patches também exigem um executável compatível. |
| Resolução interna | 1920×1080, **1280×720**, 960×540, 854×480 ou 640×360. |
| Desempenho | Patch opcional de 60 FPS. A taxa efetiva varia com a cena, o aparelho, a temperatura e o driver. |
| Gráficos | Ajustes de profundidade de campo, bloom, oclusão de ambiente, marcas nas superfícies, sombras dinâmicas e instâncias de grama. |
| HUD | Modos mínimo, compacto e completo, com posição e tamanho ajustáveis. |
| Saves | A versão 1.00 usa saves separados da 1.17. A exportação em ZIP inclui ambas. Faça um backup antes de importar ou desinstalar. |

### Personalizar os controles

Abra **Controles → Editar layout do controle** no painel da partida. Arraste um botão ou analógico para movê-lo. Mantenha o primeiro dedo sobre ele e use o segundo para ajustar o tamanho. A seta muda a barra de edição de lugar para liberar a área coberta.

Uma borda vermelha indica uma posição inválida. Soltar o controle nessa posição desfaz o movimento. Toque em **Aplicar** para salvar ou **Cancelar** para descartar. Os estilos Personalizado e Clássico guardam layouts independentes. O botão do menu permanece fixo.

## Créditos e origem do código

### Port para Android

- **[Erick Mendes · Daedalus Emulator](https://www.youtube.com/@daedalusemulator)** — integração específica de Elden Ring, suporte às versões do jogo, launcher, perfis de patches, controles, diagnósticos e otimizações de CPU e GPU. O [histórico anterior à migração](https://github.com/erickmendes22/uncharted-android/tree/4ebe7bfc4610ee5fdfac3af5da0e507bc5eb404a) inclui a base compartilhada com [Spider-Man Daedalus](https://github.com/erickmendes22/uncharted-android/tree/spiderman-daedalus-android).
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

### Interface, entrada e mídia

- **[SDL3](https://github.com/libsdl-org/SDL)** — integração da janela, eventos de toque e controles físicos.
- **[Dear ImGui](https://github.com/ocornut/imgui)** — painel durante a partida, HUD e editor de controles.
- **[FFmpeg](https://ffmpeg.org/)** e **[LibAtrac9](https://github.com/Thealexbarney/LibAtrac9)** — componentes de mídia e decodificação de áudio ATRAC9.

Agradecemos aos mantenedores, colaboradores e testadores dos projetos de origem. Consulte também os [créditos da base Android](README.uncharted.md) e a [documentação original do port para PC](README.uncharted_pc.md).

## Desenvolvimento e suporte

O identificador do aplicativo é `com.daedalus.eldenring`. Consulte o [guia de compilação Android](android/README.md) e o [workflow do projeto](.github/workflows/android.yml).

Ao [abrir uma issue](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/issues/new), informe a versão do app e do jogo, modelo do aparelho, GPU, driver, resolução, patches ativos e passos para reproduzir. Em **Diagnóstico**, use **Exportar último log** e revise os dados pessoais antes de compartilhar. Não publique arquivos do jogo ou saves.

## Licenças e direitos

[Licença do projeto](LICENSE) · [GNU GPL v3](LICENSE.GPL-3.0) · [Licenças dos componentes Android](android/LICENSES.md)

Elden Ring é um jogo da FromSoftware, publicado pela Bandai Namco Entertainment. Este projeto independente não tem vínculo oficial com FromSoftware, Bandai Namco Entertainment ou Sony Interactive Entertainment. As marcas e os conteúdos do jogo pertencem aos respectivos titulares.

## Tela cheia e ZeroFG

No menu durante a partida, **Tela cheia** alterna entre preencher a tela e preservar a proporção. A mudança vale para o próximo quadro. O menu salva a escolha no mesmo arquivo do launcher.

[ZeroFG](https://github.com/ZeroFGLabs/ZeroFG) vem desligado. Escolha 2×, 3× ou 4× durante a partida. A simulação continua limitada a 60 FPS. O Android recebe uma solicitação de alta frequência para a superfície do jogo. A saída pode passar de 60 FPS se o painel, o sistema e a GPU permitirem. A interpolação usa uma imagem de até 540p e mantém a resolução original dos quadros reais. Pode haver artefatos e custo extra de GPU.

O HUD mostra **FPS reais → FPS apresentados**. O segundo número conta os quadros reais e gerados aceitos pela fila de apresentação Vulkan, sem repetições. Não mede a varredura física do painel. O tempo em ms se refere aos quadros reais. Sem interpolação efetiva, aparece apenas a taxa real.

Créditos a ZeroFGLabs pelo ZeroFG 1.3 e ao port Android de The Last of Us pela integração de referência e correção de sincronização. A compilação usa a revisão f96473f90a7ba2e74ec79ab7419fe55b6d248c68. Licenças em `licenses/ZeroFG`.
