# OpenBF1942-Plus

<p align="center"><img src="docs/banner.svg" alt="OpenBF1942-Plus" width="100%"></p>

![Status: alpha](https://img.shields.io/badge/status-alpha-orange)
![License: AGPL-3.0](https://img.shields.io/badge/license-AGPL--3.0-blue)
![Platform: Linux | Windows | Android (experimental)](https://img.shields.io/badge/platform-Linux%20%7C%20Windows%20%7C%20Android%20(experimental)-lightgrey)
![C++17 | OpenGL 3.3](https://img.shields.io/badge/C%2B%2B17-OpenGL%203.3-lightgrey)
![Battlefield 1942](https://img.shields.io/badge/Battlefield-1942-8a7a52)
[![Docs](https://img.shields.io/badge/docs-online-f2b766)](https://opengameplus.github.io/OpenBF1942-Plus/)

[Español](README.es.md) · [English](README.md) · **Português** · [Français](README.fr.md) · [Deutsch](README.de.md) · [Русский](README.ru.md)

**Battlefield 1942 em um motor novo.** OpenBF1942-Plus é uma reimplementação independente do Refractor 1, o motor do Battlefield 1942, escrita do zero: ela lê os arquivos do próprio jogo a partir da sua instalação e os executa em sistemas modernos. O objetivo é jogar com e contra o jogo original: clientes originais no nosso servidor, nosso cliente em servidores originais.

<p align="center"><img src="docs/images/original_client.jpg" alt="O cliente original do Battlefield 1942 jogando no nosso servidor: uma rua de Berlim com bots e um T-34" width="100%"></p>
<p align="center"><sub>O jogo original, sem modificações, jogando no nosso servidor: os soldados e tanques em volta são movidos pelo OpenBF1942-Plus.</sub></p>

<table>
  <tr>
    <td><img src="docs/images/first_person.jpg" alt="El Alamein em primeira pessoa, escolhendo uma arma na barra de baixo"></td>
    <td><img src="docs/images/landing.jpg" alt="Soldados saindo da água em Omaha Beach, com um Sherman na areia"></td>
  </tr>
  <tr>
    <td><img src="docs/images/aircraft.jpg" alt="Um Spitfire sobre El Alamein com o trem de pouso recolhido"></td>
    <td><img src="docs/images/tanks.jpg" alt="Um Tiger em Kursk, tripulado por bots"></td>
  </tr>
  <tr>
    <td><img src="docs/images/stalingrad.jpg" alt="Um T-34 tripulado por bots em Stalingrado"></td>
    <td><img src="docs/images/menu.jpg" alt="O menu original de batalha instantânea, desenhado pelo nosso motor"></td>
  </tr>
  <tr>
    <td><img src="docs/images/spawn.jpg" alt="A tela de spawn original: kits, mapa grande e pontos de spawn"></td>
    <td><img src="docs/images/scoreboard.jpg" alt="O placar original em Berlim"></td>
  </tr>
</table>
<p align="center"><sub>El Alamein, Omaha Beach, Stalingrado e o menu original, desenhados pelo OpenBF1942-Plus a partir dos arquivos do jogo original. Os veículos e os companheiros são conduzidos pelos bots.</sub></p>

## O que funciona hoje

- **Os 78 mapas de Battlefield 1942, Road to Rome e Secret Weapons of WWII carregam e são renderizados**: terreno, construções, árvores, água, céu, neblina e iluminação conforme as configurações de cada mapa.
- **Cinco modos de jogo contra bots**: conquista, captura da bandeira, mata-mata em equipe, cooperativo e objetivos, cada um nos mapas que o incluem, com tickets, limite de tempo, rodadas e rotação de mapas. As equipes são preenchidas de forma equilibrada até 64 jogadores, e os mortos voltam em ondas.
- **Infantaria**: os cinco kits com carregadores e recargas, pistolas, granadas, minas, cargas explosivas e kits médicos, depósitos de suprimentos, agachar e deitar, escadas, natação e paraquedas, em primeira pessoa, com as animações do jogo.
- **Veículos**: carros, tanques, aviões e barcos que você pode pilotar, com assentos para artilheiros e passageiros, trem de pouso, armas com munição limitada reabastecidas nos depósitos de veículos, reparo com a chave do engenheiro ou nos pontos de reparo, e destroços. Os destruídos voltam a aparecer, e o jogador pode desembarcar uma lancha cheia de bots baixando a rampa.
- **Bots com um plano**: cada equipe escolhe uma estratégia dos scripts de IA do próprio mapa e manda seus bots atacar ou defender áreas, uma versão simplificada da IA estratégica do original (conquista e cooperativo). Eles seguem os mapas de navegação de cada nível, tripulam tanques e lanchas de desembarque, operam os canhões dos navios, voam e bombardeiam, procuram cobertura, lançam granadas, colocam minas, curam os feridos, reparam veículos danificados, abandonam os que ardem e recorrem à pistola.
- **Regras lidas do servidor original**: ritmo de captura e de tickets, ondas de renascimento, fogo amigo, dispersão das armas a pé e em veículos, tempos de retorno dos veículos e gravidade; o que não pôde ser lido está marcado como suposição na documentação.
- **O menu principal original**, desenhado a partir dos próprios arquivos de menu do jogo com suas fontes, transições, animações e sons: SINGLEPLAY → INSTANT BATTLE → um mapa → START o inicia, e o painel de perfis usa, cria e apaga os perfis do seu jogo. CREATE GAME abre um servidor para os amigos na sua rede, CUSTOM GAME troca de mod e OPTIONS muda teclas, vídeo e som, com mouse ou teclado.
- **Seus próprios controles**: teclas, eixos do mouse, sensibilidade e inversão vêm do seu perfil do Battlefield 1942; o mouse pilota os aviões, como no original.
- **Efeitos, som e HUD a partir dos dados do jogo**: clarões de disparo, explosões, impactos, fumaça e fogo em veículos danificados, destroços em chamas, poeira, escapamento e esteiras; armas, motores, passos, vozes, rádio e som ambiente; um HUD disposto como o original (vida e carregador, tickets, minimapa, mensagens de abates, botões de rádio, painéis de veículo).
- **Comparado com o cliente original** nos mesmos pontos de Berlim e El Alamein: construções, névoa, céu, veículos e areia dentro de cerca de 15 %; o HUD medido em capturas do original.
- **Pesquisa de rede**: duas sessões entre cliente e servidor originais gravadas; transporte, consulta do servidor, servidor mestre, 51 eventos de jogo e todas as atualizações de objetos gravadas decodificados ([network.md](docs/formats/network.md)); o nosso próprio servidor, `obf_server`, executa um nível com os seus bots e várias pessoas podem juntar-se a partir da janela do jogo (`--connect`) pelo protocolo do original (um cliente original entra e joga em Berlin, El Alamein, Midway e Kursk; inicial, com lacunas conhecidas).

> [!NOTE]
> **Alfa.** Dá para jogar do começo ao fim, contra bots e em rede, mas só uma pessoa testou, em poucos mapas, e muitos valores ainda são suposições. O menu principal original funciona, exceto a campanha; a lista da internet mostra os servidores da comunidade, e a chave do seu jogo instalado permite entrar neles (testado em um); a velocidade máxima e as marchas dos tanques e a corrida do soldado estão calibradas com uma gravação do original, os carros ainda não. O jogo original funciona no nosso servidor (testado por uma pessoa em Berlin, El Alamein, Midway e Kursk), mas não com dois jogadores dele ao mesmo tempo; o nosso já entrou de um PC e de um telefone juntos, em Berlin. Os bots ainda ficam presos em alguns lugares.

> [!IMPORTANT]
> **Nenhum conteúdo do jogo está incluído: traga seus próprios dados.** Este repositório é só código-fonte: sem executáveis, arquivos compactados, mapas, modelos, texturas ou sons. O motor os lê de uma cópia do Battlefield 1942 que **você possui legalmente**, chamada aqui de `<BF1942_DIR>`.

## Como jogar

**Windows:** baixe o zip em [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases), descompacte-o e execute `play.bat`; na primeira vez ele pede a sua pasta do Battlefield 1942, a que contém `Mods/`. Ele abre o menu principal original: SINGLEPLAY → INSTANT BATTLE → um mapa → START. A partir da v0.8.0, quando há uma versão mais nova o menu pergunta e, com YES, a instala, aqui e no Linux; no Android ele apenas avisa. O `README.txt` do zip mostra como começar direto em um mapa. Problemas: [abra uma issue](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose) com o `play.log` que ele grava.

**Linux** (x86-64; a partir da v0.5.1): descompacte o `linux-x86_64.tar.gz`, instale SDL2 e libepoxy pela sua distribuição (`sudo apt install libsdl2-2.0-0 libepoxy0`) e execute `./play.sh`, ou `./server.sh` para o servidor; o resto é como no Windows. Ninguém o testou ainda em um desktop Linux: conte para nós.

**Android** (experimental; ARM de 64 bits, Android 8 ou mais recente; a partir da v0.7.0): copie sua pasta do Battlefield 1942 para o telefone, instale o `.apk` em [Releases](https://github.com/OpenGamePlus/OpenBF1942-Plus/releases) (o Android pede para permitir apps de fora da loja) e, na primeira vez, escolha essa pasta. O app faz sua própria cópia de `Mods`, então precisa do mesmo espaço de novo; depois você pode apagar a sua. Ele abre o mesmo menu e é jogado com botões na tela, que EDIT permite mover. Testado em um único telefone: [conte como foi no seu](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose).

**O jogo original no nosso servidor** (procuram-se testadores): execute o `server.bat` do zip e depois, em um prompt de comando na sua pasta do Battlefield 1942, `BF1942.exe +restart 1 +game bf1942 +joinServer 127.0.0.1:14567 +isInternet 0` (de outro PC, o endereço do PC servidor). Use-o em casa ou com pessoas de confiança, não como servidor público. Uma pessoa jogou em Berlin, El Alamein, Midway e Kursk, com aviões e navios; outros mapas e vários jogadores ao mesmo tempo ainda não foram testados: [conte como foi](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues/new/choose), com o `server.log` que ele grava.

**A partir do código** (Linux, Windows): compile o motor (veja [Compilação](#compilação)) e aponte-o para essa pasta:

```sh
build/obf_mapview "<BF1942_DIR>" bf1942 --menu                   # o menu principal original
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --play 2      # conquista no time 2, kit de assalto
build/obf_mapview "<BF1942_DIR>" bf1942 Omaha_Beach --play 2 --mode coop   # cooperativo com a IA estratégica
build/obf_mapview "<BF1942_DIR>" bf1942 Wake                     # câmera livre
build/obf_mapview "<BF1942_DIR>" bf1942 El_Alamein --drive Willy  # um veículo na frente da câmera
build/obf_sim "<BF1942_DIR>" bf1942 El_Alamein --play 2 --sim 600 # sem janela: 10 minutos de conquista, em texto
```

| Controles | |
|---|---|
| Mover, olhar | WASD, mouse (capturado; F10 libera), shift anda, espaço pula, 9 abre o paraquedas na queda |
| Armas | botão esquerdo atira, botão direito dá zoom, R recarrega, 1–9 armas do kit (ou a roda: atirar pega a destacada na barra), com as cargas explosivas o botão direito pega o detonador e atirar as detona; as granadas saem com força total no botão esquerdo e, no direito, mais forte quanto mais ele é segurado; em um veículo o botão direito (ou o 0 do teclado numérico) solta bombas ou dispara a metralhadora coaxial |
| Postura, visão | ctrl esquerdo agacha, Z deita, C ou V num veículo: de dentro ou de fora |
| Surgimento, mapa | escolha um ponto de surgimento no mapa e uma classe (mouse ou 1–5), depois DONE; Enter abre essa tela a qualquer momento, M mostra o mapa grande, Tab pressionado o placar |
| Veículos | E entra / sai, 1–8 troca de assento, WASD dirige, o mouse mira as torres |
| Rádio | F1–F7 abre um menu, depois F1–F7 envia uma mensagem; F8 mostra ou oculta os botões de rádio |
| Aviões | W / S acelerador, mouse ou setas arfagem e rolagem, A / D leme |
| Lanchas de desembarque | seta para cima baixa a rampa (na praia, os bots descem), seta para baixo a levanta |
| Câmera livre | botão direito olha, WASD / QE movem, shift rápido; C mostra as malhas de colisão; Esc sai |

Estes são os padrões; a pé, em veículos e em aviões são usadas as teclas do seu perfil do jogo.

## Roteiro

A ordem, com os motivos e os critérios de saída, está em [docs/roadmap/roadmap.md](docs/roadmap/roadmap.md):

1. **Consolidar** (feito): o jogo como biblioteca, um renderizador e executáveis enxutos; CI.
2. **Pesquisa do protocolo de rede** (duas sessões gravadas, a maior parte do tráfego decodificada): em paralelo com as etapas abaixo.
3. **IA** (navegação e IA estratégica prontas; os bots ainda ficam presos em alguns lugares), **áudio** (quase todos os sons), **HUD** (disposto como o original; faltam algumas peças).
4. **Soldados e armas completos** (quase feito), **tripulações de veículos** (terra, mar e pilotos feitos), **efeitos** (partículas e destroços em chamas feitos).
5. **Fidelidade**: medir o original e calibrar (velocidades de tanques e soldados feitas).
6. **Modos de jogo** (feito: os cinco modos, limite de tempo, rotação), **menus** (o menu principal funciona, exceto a campanha).
7. **Rede**: servidor e cliente próprios (o jogo original entra no nosso servidor e joga em quatro mapas), depois o nosso cliente em servidores originais (entra e joga em seis mapas, a pé e com tanques, aviões e barcos; pela internet entrou em um, com a chave do jogo instalado; por agora só em servidores sem verificação de conteúdo).
8. **Renderização**, **distribuição** (pacotes para Windows, Linux e, de forma experimental, Android a cada versão; widescreen, mods).

## Para colaboradores

Todo tipo de ajuda conta: testar e relatar o que está errado, comparar com o jogo original, ou código. As [issues](https://github.com/OpenGamePlus/OpenBF1942-Plus/issues) têm rótulos por área (rendering, vehicles, bots, menus, network, platform); `good first issue` marca um bom lugar para começar. A documentação técnica, em inglês, começa em [docs/README.md](docs/README.md): formatos de arquivo, decisões de arquitetura e dívida conhecida. [AGENTS.md](AGENTS.md) é o ponto de entrada para agentes de programação com IA.

## Compilação

C++17, CMake, SDL2, OpenGL 3.3 (libepoxy) e Jolt Physics, que o CMake baixa na primeira configuração. No Debian ou Ubuntu:

```sh
sudo apt install cmake g++ git libsdl2-dev libepoxy-dev
cmake -S . -B build && cmake --build build -j
ctest --test-dir build
# -> build/obf_mapview (janela), build/obf_sim (sem janela), build/obf_server (servidor)
```

No Windows: MSVC (Visual Studio 2019 Build Tools ou posterior) com vcpkg; os comandos exatos estão no [SYSTEM_SUMMARY](docs/ai/SYSTEM_SUMMARY.md#commands). O app de Android é compilado com `android/build.sh`; o que ele precisa também está lá.

<details>
<summary><b>Ferramentas em Python</b></summary>

Leitores dos formatos do jogo, só com a biblioteca padrão do Python 3.

```sh
python3 tools/rfa.py list    "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa"
python3 tools/rfa.py extract "<BF1942_DIR>/Mods/bf1942/Archives/ai.rfa" out/
python3 tools/conscript.py "<BF1942_DIR>" bf1942 Wake    # carregar um mapa, imprimir um resumo
python3 tools/sm.py "<BF1942_DIR>" bf1942 standardMesh/willy_hul_m1 out/jeep   # OBJ + texturas
python3 -m unittest discover tools     # testes
python3 tools/check_docs.py            # verificações da documentação
```

</details>

<details>
<summary><b>O que fica onde</b></summary>

| Caminho | Conteúdo |
|---|---|
| `engine` | O motor em C++: arquivos compactados, scripts, malhas, terreno, animação, física, regras de jogo, IA, áudio, HUD, renderizador e os executáveis |
| `android` | O app de Android: suas telas em Java e o script que o compila |
| `tools` | Leitores dos formatos em Python, o verificador de documentação e seus testes |
| `docs/formats` | As especificações dos formatos de arquivo e de rede |
| `docs/architecture` | Camadas, fronteiras e as decisões de arquitetura (ADRs) |
| `docs/roadmap` | O roteiro e a dívida conhecida |
| `docs/ai` | A camada de memória para agentes de IA |

</details>

## Transparência

- **Quem mantém:** OpenGamePlus. Gosto de jogos antigos e quero continuar jogando Battlefield 1942 com amigos nos sistemas de hoje, com um motor aberto que a comunidade possa manter vivo.
- **Como o trabalho é feito:** trabalho com o [Claude Code](https://claude.com/claude-code), o assistente de programação da Anthropic. O código e a documentação, incluindo este README e suas traduções, são escritos com a ajuda dele. Os commits feitos assim levam uma linha `Co-Authored-By: Claude` na mensagem, para que possam ser identificados no histórico com `git log`.
- **Código original:** nenhum código do motor original é copiado para este repositório. O motor é escrito a partir dos arquivos de dados do jogo, da observação do jogo original em execução e de fatos lidos em pesquisas de terceiros, incluindo as descompilações publicadas do servidor dedicado de Linux e do cliente de Mac, lidas para extrair fatos e nunca copiadas ([referências](docs/references.md)).
- **O que não é:** não é um projeto oficial e não é afiliado à Electronic Arts nem à DICE. Não contém arquivos do jogo.

## Aviso

Esta é uma reimplementação independente do motor Refractor 1. Ela não é afiliada, autorizada, patrocinada nem endossada pela Electronic Arts Inc., EA Digital Illusions CE (DICE) ou qualquer de suas afiliadas.

"Battlefield" e "Battlefield 1942" são marcas registradas da Electronic Arts Inc. Elas são usadas neste repositório apenas para identificação e interoperabilidade, para descrever o que o motor executa. Nenhum direito sobre essas marcas é reivindicado.

Este projeto não fornece nem ajuda a obter dados do jogo protegidos por direitos autorais. Para usá-lo com conteúdo real do jogo, você deve fornecer os arquivos de dados de uma cópia do Battlefield 1942 que possua legalmente.

Se você é titular de direitos e acredita que algo aqui não deveria ser distribuído, abra uma issue ou entre em contato com o mantenedor e isso será tratado prontamente.

As capturas de tela mostram conteúdo do Battlefield 1942, propriedade da Electronic Arts Inc., apenas para identificação.

## Licença

[GNU Affero General Public License v3.0](LICENSE). Quem distribuir o motor, ou executar uma versão modificada como servidor de rede para outras pessoas, deve oferecer o código-fonte sob a mesma licença. As bibliotecas de terceiros mantêm as suas: SDL2 (zlib), libepoxy (MIT) e Jolt Physics (MIT).

## Créditos

- [Jolt Physics](https://github.com/jrouwe/JoltPhysics), [SDL](https://www.libsdl.org/) e [libepoxy](https://github.com/anholt/libepoxy)
- Electronic Arts / DICE, pelo jogo
