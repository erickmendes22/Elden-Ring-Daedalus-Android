# Elden Ring Daedalus Android 0.1.0

**Primeira versão pública do port para Android ARM64.** Jogue com sua cópia de Elden Ring para PS4, personalize os controles de toque e ajuste a apresentação dos quadros durante a partida.

[Build verificada](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/actions/runs/50428832687) · [Código da versão](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android/tree/3bbb7afd4fd05100832bd035f1299a67ea8f5ea3) · [Guia e créditos](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android#créditos-e-origem-do-código)

## Jogo, atualização e saves

- Reconhecimento das versões **1.00 e 1.17**. O app verifica o executável antes de aplicar os patches.
- Selecione uma pasta existente ou instale **jogo, atualização e DLC por PKG** diretamente no destino. O instalador verifica o identificador do título e permite retomar instalações compatíveis interrompidas.
- Além do backup local e da restauração da cópia mais recente, há transferência por ZIP. Os saves da 1.00 e da 1.17 ficam em perfis separados. Exporte os dois em ZIP e restaure os perfis incluídos no arquivo. O app faz uma cópia dos dados atuais antes da substituição.

## Imagem e desempenho

- **1080p, 720p, 540p, 480p e 360p**. A configuração inicial é 720p, com o patch de 60 FPS ativado. A taxa alcançada varia por aparelho e cena.
- Opções independentes para desativar profundidade de campo, bloom, SSAO, marcas nas superfícies e sombras dinâmicas de objetos. A grama tem os modos Padrão e Reduzida.
- Driver **Turnip V41 Elden Ring ER16 Profile G8** incluído. Também é possível baixar, importar e remover drivers personalizados.
- **ZeroFG 1.3** opcional, com 2×, 3× e 4×. A saída pode passar de 60 FPS em telas compatíveis. O jogo continua limitado a 60 quadros reais por segundo.
- A HUD distingue **FPS reais → FPS com geração**. Por exemplo, `30 → 90` representa 30 quadros reais e 60 interpolados por segundo. Com o ZeroFG desligado, aparece apenas a taxa real.

## Controles e interface

- Abra o menu pelo botão na tela, deslize de uma borda lateral para dentro ou pressione **L3 + R3**. Alterne a tela cheia e o ZeroFG sem reiniciar.
- Use um controle físico ou os dois analógicos de toque. Mova e redimensione os comandos no editor. Os estilos Personalizado e Clássico mantêm layouts independentes.
- Ajuste posição e tamanho da HUD nos modos mínimo, compacto e completo. Exporte logs e capturas de GPU para diagnóstico.
- Interface em 12 idiomas, com seleção automática. Alguns avisos técnicos permanecem em inglês.

## Antes de instalar

Requer **Android 13 ou superior**, ARM64 e Vulkan compatível. O APK não inclui o jogo, atualizações ou DLCs. Faça backup dos saves antes de atualizar. O instalador exige `APP_VER 01.00` para o PKG base e `01.17` para o PKG de atualização. A atualização substitui arquivos na pasta do jogo.

O ZeroFG vem desligado, usa GPU adicional e pode apresentar artefatos. Comece com ele desligado para medir o desempenho real. A validação da build e da assinatura não garante desempenho ou estabilidade em todos os aparelhos.

## Créditos

Port Android por **Erick Mendes · Daedalus Emulator**, com base nos projetos de revvv991, Supermedo e deadinside28. Agradecimentos a ducvd89, RedVorteX-TV, spacepepperoni, FEX-Emu, shadPS4, Bachata S4, Mesa, StevenMXZ, bylaws, videobitva, ZeroFGLabs, SDL, Dear ImGui, FFmpeg, LibAtrac9 e aos colaboradores e testadores. [Contribuições e bibliotecas](https://github.com/erickmendes22/Elden-Ring-Daedalus-Android#créditos-e-origem-do-código).

## Identificação do APK

**Versão do aplicativo** `0.1.0` · **versionCode** `110100` · **Pacote** `com.daedalus.eldenring`

SHA-256 do APK `Elden-Ring-Daedalus-0.1.0.apk`

```text
4708339a20c6091b04dc0e3b4ae34f487433ab529ec4e778f4e2431864e0d3cd
```
