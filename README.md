<div align="center">

<img src="docs/assets/demo.gif" alt="A telinha com três sessões: uma digitando no notebook, uma pulando e pedindo permissão, outra pensando" width="720">

# ◆ agentdeck-esp32

### Suas sessões do Claude Code e de outras IAs, vivas na mesa.

Um bichinho para cada sessão, numa telinha ESP32-S3 pelo Wi-Fi.<br>
Bata o olho e saiba quem está trabalhando, quem terminou e quem está esperando você.

![ESP32-S3](https://img.shields.io/badge/ESP32--S3-E7352C?style=for-the-badge&logo=espressif&logoColor=white)
![C++17](https://img.shields.io/badge/C++17-00599C?style=for-the-badge&logo=cplusplus&logoColor=white)
![PlatformIO](https://img.shields.io/badge/PlatformIO-F5822A?style=for-the-badge&logo=platformio&logoColor=white)
![macOS, Windows e Linux](https://img.shields.io/badge/macOS_·_Windows_·_Linux-555?style=for-the-badge)
![Licença MIT](https://img.shields.io/badge/licença-MIT-35C9B8?style=for-the-badge)

[**Estados**](#-o-que-cada-bichinho-conta) · [**Telas**](#-telas) · [**Começar**](#-começar) · [**Como funciona**](#-como-funciona) · [**Desenvolver**](#-desenvolver) · [**Licença**](#-licença-e-aviso)

<sub>Projeto pessoal e independente. Sem vínculo com a Anthropic nem com as outras empresas citadas.</sub>

</div>

<br>

## ◆ O que cada bichinho conta

<table>
<tr>
<td align="center"><img src="docs/assets/pet-digitando.gif" width="170" alt="Bichinho digitando num notebook"><br><b>Trabalhando</b><br><sub>editando, rodando, buscando</sub></td>
<td align="center"><img src="docs/assets/pet-pensando.gif" width="170" alt="Bichinho olhando para cima com uma roda de pontos girando"><br><b>Pensando</b><br><sub>olhando para o alto</sub></td>
<td align="center"><img src="docs/assets/pet-esperando.gif" width="170" alt="Bichinho pulando com uma exclamação"><br><b>Precisa de você</b><br><sub>a moldura da tela pulsa junto</sub></td>
<td align="center"><img src="docs/assets/pet-festa.gif" width="170" alt="Bichinho comemorando com confete"><br><b>Terminou</b><br><sub>com direito a confete</sub></td>
</tr>
<tr>
<td align="center"><img src="docs/assets/pet-parado.gif" width="170" alt="Bichinho parado olhando em volta"><br><b>Parado</b><br><sub>esperando o próximo prompt</sub></td>
<td align="center"><img src="docs/assets/pet-dormindo.gif" width="170" alt="Bichinho dormindo"><br><b>Dormindo</b><br><sub>10 min parado, ou computador fora do ar</sub></td>
<td align="center"><img src="docs/assets/pet-erro.gif" width="170" alt="Bichinho com olhos em xis"><br><b>Erro</b><br><sub>a sessão parou com falha</sub></td>
<td align="center"><img src="docs/assets/pet-sem-tokens.gif" width="170" alt="Bichinho cansado com bateria vazia"><br><b>Sem tokens</b><br><sub>limite de uso atingido</sub></td>
</tr>
</table>

<div align="center">
<img src="docs/assets/especies.gif" alt="Seis bichinhos diferentes: Claude Code, Codex, Gemini, Cursor, Grok e Windsurf" width="480"><br>
<sub><b>Uma espécie para cada IA.</b> Veja <a href="#outras-ias">como ligar as outras</a>.</sub>
</div>

Cada sessão tem a sua cor. Os subagentes aparecem como **mini-bichinhos** ao lado dela.

## ◆ Telas

<table>
<tr>
<td width="50%"><img src="docs/assets/detail.png" alt="Detalhes de uma sessão com a lista de ações"><br><b>Detalhes.</b> Toque num bichinho para ver as últimas ações e a última resposta.</td>
<td width="50%"><img src="docs/assets/pending.png" alt="Detalhes de uma sessão com um pedido de permissão"><br><b>Pedido aberto.</b> O comando que está esperando a sua permissão no computador.</td>
</tr>
<tr>
<td><img src="docs/assets/computadores.png" alt="Grade com sessões de três computadores, um deles fora do ar"><br><b>Vários computadores.</b> Até três juntos, como <code>projeto@computador</code>.</td>
<td><img src="docs/assets/menu.png" alt="Menu com as opções adicionar computador, trocar o Wi-Fi e esquecer computadores"><br><b>Menu.</b> Segure o dedo na tela para abrir.</td>
</tr>
<tr>
<td><img src="docs/assets/paginas.png" alt="Grade com seis sessões e indicação de página"><br><b>Muitas sessões.</b> Seis por página, que trocam sozinhas ou com um toque no rodapé.</td>
<td><img src="docs/assets/pair.png" alt="Tela de pareamento com código de seis dígitos"><br><b>Pareamento.</b> O mesmo código na tela e no terminal.</td>
</tr>
</table>

O rodapé traz a sessão mais urgente, quantas estão em cada situação e a hora.

> As imagens saem do [simulador](#-desenvolver), que roda o mesmo código de desenho da placa. Os projetos mostrados são fictícios.

## ◆ Começar

**Você precisa de:**
- uma **Guition JC3248W535** (ESP32-S3 N16R8 com tela touch de 3,5")
- um computador com **macOS, Windows ou Linux**, o Claude Code e o [Node](https://nodejs.org) 20 ou mais novo
- [PlatformIO](https://platformio.org/install/cli) para gravar

**1. Grave o firmware** com a placa na USB:

```bash
git clone https://github.com/Lucasfog/agentdeck-esp32.git
cd agentdeck-esp32
pio run -t upload
```

**2. Ligue a ponte no computador**, na pasta do projeto. Ela inicia sozinha no login:

```bash
./agentdeck install
```

Os comandos são os mesmos no PowerShell. No Prompt de Comando (`cmd`), use `agentdeck` sem o `./`.

**3. Conecte a telinha ao Wi-Fi.** Aponte a câmera do celular para o QR e escolha a sua rede (2,4 GHz) na página que abrir.

**4. Pareie.** A telinha acha o computador sozinha e mostra um código:

```bash
./agentdeck pair
```

Confira o código e confirme. Daí em diante ela só precisa de energia: qualquer carregador USB serve.

| Comando | O que faz |
|---|---|
| `./agentdeck status` | Sessões e aparelhos pareados |
| `./agentdeck revoke <id>` | Tira o acesso de uma telinha |
| `./agentdeck connect [ia]` | Mostra também [outras IAs](#outras-ias) |
| `./agentdeck uninstall` | Desliga a ponte e as outras IAs |

### Gestos

| Gesto | O que faz |
|---|---|
| Toque num bichinho | Abre os detalhes; outro toque volta |
| Toque no rodapé | Próxima página |
| Dedo parado por 4 s | Abre o menu: adicionar computador, trocar o Wi-Fi ou esquecer os pareamentos |

### Outras IAs

O Claude Code aparece sozinho. As outras você liga uma vez, em cada computador:

```bash
./agentdeck connect          # mostra quais foram encontradas
./agentdeck connect codex    # liga
./agentdeck disconnect codex # desfaz
```

| IA | Nome no comando | Pedido de permissão | Situação |
|---|---|---|---|
| **Codex** | `codex` | sim | Testado com a versão 0.177.1. Depois de ligar, digite `/hooks` no Codex e confie nos hooks do agentdeck |
| **Gemini CLI** | `gemini` | sim | Testado com a versão 0.46.0 |
| **Windsurf** (Devin Desktop) | `windsurf` | sim | Experimental |
| **Grok Build** | `grok` | talvez | Experimental |
| **Cursor** | `cursor` | não | Experimental. Mostra cada ação só depois de pronta |

**Experimental** quer dizer que foi feito pela documentação e ainda não foi testado com o programa de verdade.

- O `connect` acrescenta [hooks](bridge/connect.mjs) à configuração da IA. Os que já estavam lá ficam, e uma cópia do arquivo vai para `~/.agentdeck-esp32/backups`.
- O hook só avisa: nunca aprova, bloqueia ou responde. Com a ponte desligada, a IA segue normal.
- A sessão aparece no primeiro evento e sai depois de 30 minutos parada, ou quando o programa fecha (no macOS e no Linux).
- Depois que você aprova um comando, o bichinho pode seguir pedindo permissão até o comando terminar.
- Se mover a pasta do projeto ou trocar a versão do Node, rode o `connect` de novo.

### Mais de um computador

A telinha acompanha até **três** ao mesmo tempo. No computador novo, ligue a ponte (`./agentdeck install`), abra o menu da telinha, toque em **Adicionar computador** e confirme com `./agentdeck pair`.

- Se um computador cair, só os bichinhos dele dormem. Depois de 10 minutos, eles saem da tela.
- Para tirar só um, use `./agentdeck status` e `./agentdeck revoke <id>` nele.
- O nome vem do sistema. Para mudar, defina a variável `AGENTDECK_ESP32_NAME` no ambiente da ponte.

## ◆ Como funciona

```mermaid
flowchart LR
    A["Claude Code<br>~/.claude"] -- "só leitura" --> B["Ponte agentdeck<br>no computador"]
    D["Codex, Gemini<br>e outras"] -- "hooks" --> B
    B -- "HTTPS na rede local" --> C["Telinha<br>ESP32-S3"]
```

- **Claude Code sem hooks:** a ponte lê os arquivos que o Claude Code já mantém (sessões abertas e transcritos). Não instala nem altera nada nele, e não tem dependências.
- **Descoberta:** a ponte se anuncia por mDNS. Se o IP do computador mudar, a telinha o encontra de novo.
- **Tempo real:** long-poll. A resposta sai assim que algo muda.
- **Vários computadores:** uma conexão independente para cada um, com os horários convertidos para o relógio da placa.
- **Quedas:** se o computador sumir, os bichinhos dormem, a tela avisa e a reconexão é automática.
- **Desenho:** renderizador próprio num framebuffer de 480x320, a cerca de 21 quadros por segundo.

### Segurança

- O certificado da ponte é guardado no pareamento e conferido em **toda** conexão, antes de o token ser enviado.
- A API **só lê**: não existe rota que aprove pedidos, mande prompts ou mude algo no computador. Só atende a rede local.
- Formatos comuns de token e senha são mascarados nos comandos, mas o filtro não pega tudo. Quem vê a telinha vê nomes de arquivos, comandos e trechos de respostas.
- O token e a senha do Wi-Fi ficam na memória da placa **sem criptografia**. Se perder a placa, use `./agentdeck revoke`.

### Por sistema

| | Início automático | Se a telinha não achar o computador |
|---|---|---|
| **macOS** | LaunchAgent | Permita conexões do `node` no firewall, se ele estiver ligado |
| **Windows** | Pasta Inicializar | Permita o Node.js em **redes privadas** e confira se o seu Wi-Fi está marcado como rede privada |
| **Linux** | systemd do usuário | Libere as portas 47870/tcp e 5353/udp. Para rodar sem login: `loginctl enable-linger` |

**WSL:** rode a ponte dentro do WSL, onde ficam os arquivos do Claude Code, com a [rede espelhada](https://learn.microsoft.com/windows/wsl/networking#mirrored-mode-networking) ligada. Esse caso não foi testado.

### Limites

- Computador ligado e na mesma rede. Só Wi-Fi de 2,4 GHz.
- Os arquivos do Claude Code são internos e podem mudar de formato. Testado com a versão 2.1.352.
- O relógio usa o horário de Brasília. Para mudar, edite `DECK_TZ` em [`src/config.h`](src/config.h).

## ◆ Desenvolver

```
bridge/     a ponte no computador                       (Node, sem dependências)
lib/core/   modelo, leitura do snapshot, HTTP e texto   (C++ puro, testado no computador)
lib/ui/     canvas, bichinhos e telas                   (C++ puro, testado no computador)
src/        painel, toque, Wi-Fi e conexão com a ponte  (só na placa)
sim/        a interface no computador, em PNG e GIF
tools/      fonte, prévias e captura da tela da placa
```

```bash
npm test                              # testes da ponte
pio test -e native                    # testes da interface
tools/preview.sh                      # gera as telas em build/preview (precisa do ffmpeg)
tools/shot.py tela.png --log 12       # captura a tela real pela USB (reinicia a placa)
tools/shot.py --log 12 --cmd i        # quadros por segundo e memória
```

No macOS, se o linker reclamar do SDK, aponte um anterior: `export SDKROOT=/Library/Developer/CommandLineTools/SDKs/MacOSX26.sdk`.

## ◆ Licença e aviso

Código aberto sob a licença [MIT](LICENSE): pode usar, modificar e compartilhar, mantendo o aviso de copyright. Vem sem garantia. A fonte JetBrains Mono segue a [OFL](tools/fonts/OFL.txt).

Projeto pessoal e independente, **sem nenhum vínculo com a Anthropic, a OpenAI, o Google ou as outras empresas citadas**. Os nomes dos produtos são marcas dos seus donos e aparecem só para dizer com o que o projeto funciona. Os bichinhos são desenhos originais. Também não tem relação com outros projetos chamados AgentDeck. Detalhes e licenças de terceiros no [AVISO](AVISO.md).

<div align="center">
<br>
<img src="docs/assets/boot.gif" alt="Tela de abertura: o comando agentdeck sendo digitado e o bichinho surgindo" width="420">
</div>
