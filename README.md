# Velkyns Mouse 2.0.0

Configurador autoral para o mouse **Knup KP-MU021**, feito para o Julio.
Central de configurações com navegação lateral (Visão geral, Sensibilidade, Botões, Iluminação, Perfis e Configurações), fundo #101116 e lavanda #B8A7FF, seguindo a referência de design do Julio.

## O que ele faz

- **Perfil Padrão fixo**: sem remapeamento, é o ativo ao abrir o app e para onde ele volta ao sair de um jogo ou programa com perfil; não pode ser apagado.
- **Perfis por programa** (Warframe, Valorant, Chrome, Discord e os que você criar),
  com **troca automática** quando o jogo ou programa abre.
- **Botões laterais** remapeáveis: tecla, atalho ou macro do perfil.
  Clique numa linha para trocar a ação.
- **Macros**: sequência de teclas com atrasos, ex.: `4,150,ctrl`
  (aperta 4, espera 150 ms, aperta Ctrl).
- **Sensibilidade**: os seis níveis de DPI (400 a 7.200) como referência visual, separados da **sensibilidade fina** por perfil (velocidade do ponteiro do Windows), que o app aplica de verdade.
- **Rodinha configurável** por perfil: padrão, volume, zoom ou página.
- Mora na **bandeja** do Windows, leve (C++ nativo, sem framework pesado),
  com opção de iniciar junto com o Windows.
- **Animação de inicialização** autoral curta, menos de 1 s, sem piscar e sem tela preta depois, combinando com a visão geral; interface viva e suave, com hover, seleção deslizando, transições curtas e o botão lateral acendendo no desenho ao apertar o físico.
- **Iluminação**: prévia do efeito RGB como referência visual (Ciclo RGB, cor fixa ou desligado).
- **Atualizador automático** pelo GitHub Releases
  (`eVelkyns/velkyns-mouse`): modos automático, só avisar ou desligado,
  botão "verificar agora", conferência de hash SHA256 antes de instalar
  e configurações preservadas. Nunca atualiza escondido sem o modo
  automático ligado por você.

## O que ele não faz (de propósito, porque não dá)

DPI e cor do RGB do KP-MU021 são controlados **só pelo botão físico do
mouse**; nenhum programa consegue mudar isso nesse modelo. O app mostra
isso na tela em vez de fingir que controla.

## Instalação

Rode `VelkynsMouse-Instalador.exe`. Instalador, desinstalador e
atualizador são 100% autorais, sem NSIS/Inno/WiX ou qualquer instalador
genérico. Instala só para o seu usuário em
`%LOCALAPPDATA%\VelkynsMouse`, sem pedir administrador, cria atalhos no
Menu Iniciar (e na área de trabalho, se você marcar) e registra o
desinstalador próprio no Windows.

Suas configurações ficam em `%APPDATA%\VelkynsMouse\config.json` e são
preservadas ao atualizar ou reinstalar.

Se o Windows mostrar o SmartScreen, é porque o instalador não tem
assinatura digital paga: clique em **Mais informações → Executar assim
mesmo**.

## Uso rápido

1. Abra o app; o perfil ativo aparece na barra lateral e no centro.
2. Clique num perfil da pílula para ativar e editar.
3. Clique nas linhas (botão lateral, macro, rodinha) para trocar a ação.
4. Em **+ Novo perfil**, crie um perfil e informe o arquivo do programa
   (ex.: `Warframe.x64.exe`) para a troca automática funcionar.
5. Fechar a janela manda o app para a bandeja; para sair de verdade,
   botão direito no ícone da bandeja → **Sair**.

## Compilar

Requer MinGW-w64/LLVM-MinGW no PATH:

```sh
./build.sh
```

Gera `dist/VelkynsMouse.exe` e `dist/VelkynsMouse-Instalador.exe`.

## Releases e atualização

Publique no GitHub uma release com tag `vX.Y.Z` contendo
`VelkynsMouse-Instalador.exe` e, se quiser a conferência de integridade,
um arquivo `.sha256` com o hash do instalador. O app compara a versão,
baixa, confere o hash e instala em modo silencioso preservando a config.
