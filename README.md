# Semáforo Inteligente com Prioridade para Ambulâncias em Frente a Hospital

**Grupo 01:** Álvaro e Igor
**Disciplina:** Sistemas Embarcados e Prototipação — Prof. Emmanuel Andrade — POLI/UPE (2026)

Semáforo feito com ESP32 para a via **em frente a um hospital**. Quando uma ambulância vai sair ou entrar, o
botão de emergência na saída de ambulâncias, o celular (Bluetooth) ou a central (dashboard) fecham a via por
20 s para ela passar. No resto do tempo, o verde fica com os carros e a travessia de pacientes, acompanhantes
e funcionários abre só quando alguém aperta o botão de pedestre. À noite o semáforo fica no amarelo
piscante (sem perder a prioridade da ambulância), e a central é avisada quando a lâmpada vermelha queima.

Usuários: o **hospital**, que aciona a prioridade, e o **órgão de trânsito** (ex.: CTTU), que acompanha o
semáforo pelo ThingsBoard, ajusta tempos e recebe os alarmes. O técnico configura no local pelo Bluetooth, e o
histórico fica num banco SQLite gravado pelo Node-RED.

- 🎥 Vídeo: https://youtu.be/QNM5jEw5u28
- 📄 Relatório (REPA): [PDF](relatorio/Relatorio_REPA_Semaforo_Inteligente.pdf) · [DOCX](relatorio/Relatorio_REPA_Semaforo_Inteligente.docx)

## Arquitetura

```
 Celular do técnico ──BLE──┐
                           ▼
 Sensores/LEDs ──────── ESP32 ──Wi-Fi (hotspot)── MQTT :1883 ──► ThingsBoard ──► Dashboard
                                                                     │  alarmes, RPC
                                                                     ▼ REST (rule chain)
                                                                  Node-RED ──► SQLite
                                           (ThingsBoard e Node-RED em Docker no notebook)
```

## Entradas e saídas

| Componente | Tipo | GPIO | Função |
|---|---|---|---|
| LED vermelho | saída digital | 18 | fase vermelha (carros param, pedestre atravessa) |
| LED verde | saída digital | 19 | fase verde para os carros |
| Botão de pedestre | entrada digital, interrupção | 4 | pedido de travessia (debounce 50 ms) |
| Botão de emergência | entrada digital | 23 | saída de ambulâncias do hospital: fecha a via por 20 s |
| LED amarelo | saída PWM | 22 | transição e piscante noturno, brilho conforme a luz |
| LDR + 10 kΩ | entrada analógica | 35 | luz ambiente em %, liga o modo noturno |
| Potenciômetro 10 kΩ | entrada analógica | 34 | tempo mínimo de verde (10 a 60 s) |
| Tensão no LED vermelho | entrada analógica | 32 | detecta lâmpada queimada |

4 digitais + 4 analógicas. Analógicas no ADC1 (o ADC2 não funciona com o Wi-Fi).
Esquema de ligação: [`docs/ligacoes.md`](docs/ligacoes.md).

## Funcionamento

- **AUTO:** verde para os carros até alguém apertar o botão de pedestre. O verde dura no mínimo o tempo do
  potenciômetro; depois vêm 3 s de amarelo e 15 s de vermelho para a travessia. O tempo de espera de cada
  pedestre é medido e enviado.
- **Noite:** com luz abaixo de 25 % por 5 s, entra no amarelo piscante (brilho reduzido); volta acima de 35 %.
  À noite o pedido do pedestre é atendido na hora.
- **Ambulância (emergência):** botão na saída de ambulâncias, comando `EMERG` ou RPC do dashboard: amarelo
  (se estava verde) e vermelho por 20 s para a ambulância passar. Se a via já estava fechada, o vermelho é
  estendido para 20 s. Funciona também no piscante noturno.
- **Falha:** com o vermelho aceso, tensão fora de 0,6–2,7 V no GPIO 32 indica LED aberto → evento e alarme.
- **PISCANTE** e **MANUAL:** modos para manutenção, escolhidos por Bluetooth ou pelo dashboard.
- Sem Wi-Fi, tudo continua funcionando; a reconexão é automática e os eventos ficam numa fila.
- Sem `delay()`: tudo por `millis()`, máquina de estados e flags.

Protocolos: [`docs/protocolo_ble.md`](docs/protocolo_ble.md) e [`docs/mqtt.md`](docs/mqtt.md).

## Estrutura

```
firmware/semaforo_inteligente/   firmware Arduino (.ino) e secrets_example.h
nodered/                         Dockerfile e data/flows.json (fluxo que grava no SQLite)
sql/                             schema.sql e consultas.sql
thingsboard/                     exports do dashboard, perfil (alarmes) e rule chain
docs/                            ligações, protocolos, configuração do ThingsBoard, roteiro do vídeo
scripts/configurar_thingsboard.py  configura o ThingsBoard inteiro e grava o token no secrets.h
scripts/testar_sem_esp32.sh      envia telemetria falsa para testar a plataforma
CLAUDE.md                        contexto e instruções para quem usa o Claude Code no projeto
docker-compose.yml               ThingsBoard + Node-RED
```

## Como reproduzir

### 1. Plataforma (notebook)

Requisitos: Docker Desktop (ou Docker Engine) com pelo menos 4 GB de RAM livres.

```bash
docker compose up -d --build
```

- ThingsBoard: http://localhost:8080 — `tenant@thingsboard.org` / `tenant` (a 1ª subida demora alguns minutos)
- Node-RED: http://localhost:1880 — o fluxo e as tabelas já vêm prontos

Configure o ThingsBoard com um comando (cria perfil com alarmes, device, repasse ao Node-RED e dashboard, e
grava o token e o IP no `secrets.h`; pode rodar de novo sem problema):

```bash
python scripts/configurar_thingsboard.py --ip <IP do notebook no hotspot>
```

O passo a passo manual está em [`docs/thingsboard.md`](docs/thingsboard.md). Para testar sem a placa:
`TB_TOKEN=<token> ./scripts/testar_sem_esp32.sh`.

> Linux: se o Node-RED não conseguir gravar em `nodered/data`, rode `sudo chown -R 1000:1000 nodered/data`.

### 2. Firmware

1. Arduino IDE 2 com o pacote **esp32 by Espressif** (2.x ou 3.x).
2. Bibliotecas (Library Manager): **PubSubClient** (Nick O'Leary) e **ArduinoJson** 7.x.
3. Preencha o Wi-Fi no `secrets.h` (o script acima já cria o arquivo e grava IP e token; sem o script, copie
   `secrets_example.h` para `secrets.h` e preencha tudo à mão).
4. Placa **ESP32 Dev Module**, **Tools → Partition Scheme → Huge APP (3MB No OTA/1MB SPIFFS)** (Wi-Fi + BLE não cabem no esquema padrão).
5. Grave e abra o Monitor Serial em 115200. Os comandos BLE também funcionam pelo Serial.

### 3. Celular

Conecte ao **ESP32-Grupo01** com o *Serial Bluetooth Terminal* (Android) ou *nRF Connect* e envie `AJUDA`.

### 4. Banco de dados

O arquivo fica em `nodered/data/semaforo.db` (fora do git). Consultas prontas pelo navegador:

| URL | Consulta |
|---|---|
| http://localhost:1880/consultas/travessias_hora | travessias por hora e espera média |
| http://localhost:1880/consultas/espera_dia | espera do pedestre por dia (média, mín., máx.) |
| http://localhost:1880/consultas/tempo_reparo | minutos entre cada falha da lâmpada e o reparo |
| http://localhost:1880/consultas/emergencias_origem | passagens de ambulância por origem (botão, BLE, RPC) |
| http://localhost:1880/consultas/luz_hora | luz média por hora e modo noturno |
| http://localhost:1880/consultas/ultimas_leituras | últimas 20 leituras |

O SQL está em [`sql/consultas.sql`](sql/consultas.sql) e o modelo em [`sql/schema.sql`](sql/schema.sql).

## Credenciais

`secrets.h` está no `.gitignore`. O repositório só tem `secrets_example.h`, sem valores reais.
Antes do primeiro commit, confira com `git status` que `secrets.h` não aparece.

## Reaproveitamento

Partimos do firmware da atividade anterior (ESP32_BLE_IO.ino): serviço BLE Nordic UART, interrupção com
debounce e estrutura sem `delay()`. Wi-Fi, MQTT, RPC, máquina de estados do semáforo, detecção de falha,
fluxo do Node-RED e consultas foram feitos para este projeto.
