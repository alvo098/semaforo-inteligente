# Semáforo inteligente (projeto final de Sistemas Embarcados, POLI/UPE)

Semáforo com ESP32 na via **em frente a um hospital**. A emergência é a **passagem de ambulância**: botão na
saída de ambulâncias, comando BLE `EMERG` ou RPC do dashboard fecham a via por 20 s. Fora disso, verde para
os carros e travessia de pedestres sob demanda (respeitando o verde mínimo do potenciômetro), amarelo
piscante à noite (LDR) e detecção de lâmpada vermelha queimada (tensão no LED pelo GPIO 32).
Grupo: Álvaro (`alvo098`) e Igor (`IgorLekal`).

## Arquitetura

ESP32 → MQTT (porta 1883) → ThingsBoard CE 4.2 → rule chain (REST) → Node-RED → SQLite.
Celular ↔ ESP32 por BLE (Nordic UART, nome `ESP32-Grupo01`). ThingsBoard e Node-RED rodam no
`docker-compose.yml` do notebook, que precisa estar no **mesmo hotspot** que o ESP32.

| Pasta / arquivo | Conteúdo |
|---|---|
| `firmware/semaforo_inteligente/` | firmware Arduino; `secrets.h` (fora do git) vem de `secrets_example.h` |
| `nodered/data/flows.json` | fluxo que recebe `POST /tb/telemetria`, grava no SQLite e serve `/consultas/<nome>` |
| `sql/` | `schema.sql` (tabelas `leituras` e `eventos`) e `consultas.sql` |
| `thingsboard/` | exports do perfil (alarmes), rule chain e dashboard |
| `scripts/configurar_thingsboard.py` | configura o ThingsBoard inteiro e grava o token no `secrets.h` |
| `docs/` | ligações, protocolo BLE, MQTT, ThingsBoard, roteiro do vídeo |
| `relatorio/` | relatório no padrão REPA (.docx) e figuras |

## Como subir tudo num notebook novo

1. `docker compose up -d --build` (ThingsBoard em http://localhost:8080, login `tenant@thingsboard.org` / `tenant`;
   Node-RED em http://localhost:1880). A primeira subida do ThingsBoard leva uns 5 minutos.
2. Descobrir o IP do notebook **conectado ao hotspot** (`ipconfig`, adaptador Wi-Fi).
3. `python scripts/configurar_thingsboard.py --ip <IP>`: cria perfil com alarmes, device, repasse ao
   Node-RED e dashboard, e grava `TB_TOKEN` e `TB_HOST` no `secrets.h`. Pode rodar de novo sem problema.
4. O **usuário** preenche `WIFI_SSID` e `WIFI_SENHA` no `secrets.h` (não peça a senha no chat).
5. Arduino IDE 2 (ou arduino-cli): placa **ESP32 Dev Module**, **Partition Scheme: Huge APP**,
   bibliotecas **PubSubClient** e **ArduinoJson 7**. Gravar e abrir o Serial a 115200.
6. Sucesso = linha `[MQTT] conectando ao ThingsBoard... ok` no Serial e dados chegando no dashboard
   (falha aparece como `falhou (estado N)`).

Pinos (devem bater com a montagem, ver `docs/ligacoes.md`): LEDs vermelho 18, verde 19, amarelo 22 (PWM);
botão pedestre 4 (interrupção), botão emergência 23; LDR 35; potenciômetro 34; tensão no LED vermelho 32.

## Problemas conhecidos

- **MQTT estado -2** (broker inacessível): Docker parado, notebook fora do hotspot, IP do `secrets.h` diferente
  do IP atual, ou firewall do Windows bloqueando a porta TCP 1883 de entrada. O IP do hotspot pode mudar a
  cada reconexão: confira antes de demonstrar ou gravar.
- **MQTT estado 5** (não autorizado): token errado; rode o script de configuração de novo.
- **Porta 8080 ocupada**: outro ThingsBoard (de atividade anterior) rodando no Docker. Pare o outro antes.
- **Gravação falha por falta de espaço**: partição não está em Huge APP.
- Só use pinos do ADC1 (32 a 39) para entradas analógicas: o ADC2 não funciona com Wi-Fi ligado.
- O banco começa vazio num notebook novo: deixe o sistema rodando e acione os botões antes de gravar o vídeo.

## Regras do repositório

- **Nunca** commitar `secrets.h`, `.env` ou o banco `nodered/data/*.db` (estão no `.gitignore`). Rode
  `git status` antes de cada commit. Nunca mostre a senha do Wi-Fi nem o token em respostas.
- Commits sem linha `Co-Authored-By` nem qualquer atribuição ao Claude.
- Pergunte antes de mudar firewall ou outras configurações do sistema.
- Faça `git pull` antes de começar e mensagens de commit em português.

## Entrega (03/12/2026)

Faltam: link do vídeo (até 5 min, roteiro em `docs/roteiro_video.md`) no `README.md` e no relatório
(Conclusão), marcadores em amarelo do relatório (sobrenomes, ORCID, e-mail, autor da referência [5],
testes de lâmpada queimada, modo noturno e queda de rede) e exportar o relatório em PDF para `relatorio/`.
