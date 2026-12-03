# Configuração do ThingsBoard

Passo a passo para deixar o ThingsBoard pronto depois do `docker compose up -d --build`.
A interface abre em http://localhost:8080 (a primeira inicialização leva alguns minutos).
Entre como **tenant@thingsboard.org / tenant**.

> As telas abaixo seguem o ThingsBoard CE 4.2 (versão fixada no `docker-compose.yml`).
> Em versões mais novas os alarmes ficam em **Alarms → Alarm rules**; os campos são os mesmos.

## 1. Device

1. **Entities → Devices → + → Add new device**.
2. Nome: `Semaforo-Grupo01`. Perfil: crie um novo perfil chamado `semaforo` (Device profile → *Create new*).
3. Abra o device → **Copy access token**. Esse token vai em `TB_TOKEN` no `secrets.h` do firmware (nunca no repositório).

Para testar sem o ESP32: `TB_TOKEN=<token> ./scripts/testar_sem_esp32.sh`. Os valores devem aparecer em **Latest telemetry**.

## 2. Alarmes (lógica na plataforma)

Em **Profiles → Device profiles → semaforo → Alarm rules → Add alarm rule**:

| Alarm type | Criar quando | Severidade | Limpar quando |
|---|---|---|---|
| `Lampada vermelha queimada` | `falhaVermelho` (Time series, Boolean) **equal** `true` | Critical | `falhaVermelho` **equal** `false` |
| `Semaforo em piscante` | `piscante` (Time series, Boolean) **equal** `true` | Warning | `piscante` **equal** `false` |

Salve o perfil. Teste: tire o LED vermelho da protoboard durante a fase vermelha → o alarme crítico aparece; recoloque → o alarme é limpo na próxima fase vermelha.

## 3. Repasse para o Node-RED (banco SQLite)

O armazenamento do ThingsBoard não conta como banco do projeto, então cada telemetria é repassada por REST ao Node-RED.

Em **Rule chains → Root Rule Chain**:

1. Arraste um nó **Transformation → Script** com o nome `adicionar ts e device` e o código (TBEL):
   ```js
   msg.ts = metadata.ts;
   msg.device = metadata.deviceName;
   return {msg: msg, metadata: metadata, msgType: msgType};
   ```
2. Arraste um nó **External → REST API Call** com o nome `Node-RED`:
   - Endpoint URL: `http://nodered:1880/tb/telemetria`
   - Request method: `POST`
   - Header: `Content-Type: application/json`
3. Ligue **Message Type Switch → (Post telemetry) → adicionar ts e device → (Success) → Node-RED**.
   O nó `Save Timeseries` que já existe continua ligado ao *Post telemetry*.
4. Salve a rule chain (ícone ✓ no canto inferior).

`nodered` é o nome do serviço no `docker-compose.yml`; os dois containers estão na mesma rede.

## 4. Dashboard

**Dashboards → + → Create new dashboard** → `Semaforo Inteligente`. Crie um alias de entidade *Single entity* apontando para `Semaforo-Grupo01` e adicione:

| Widget (bundle) | Dados | Para que serve |
|---|---|---|
| Value card (Cards) | `fase` | Indicador da fase atual |
| Value card (Cards) | `modo` | Modo de operação |
| Value card (Cards) | `tempoVerde` (s) | Tempo de verde em vigor |
| Value card (Cards) | `luz` (%) | Luz ambiente |
| Time series chart (Charts) | `travessias`, `pedidos` | Histórico de travessias |
| Time series chart (Charts) | `luz`, `vVermelho` | Histórico dos sensores |
| Command button (Control) ×3 | RPC `setModo` params `"AUTO"`; `setModo` params `"PISCANTE"`; `emergencia` params `{}` | Botões de modo e emergência |
| Alarms table (Alarm widgets) | alias do device | Lista de alarmes |
| Timeseries table (Tables) | `evento`, `valor`, `origem` | Últimos eventos |

Isso cobre o mínimo do enunciado: indicador de valor atual, gráfico de histórico e elemento ligado aos atuadores e alarmes.

**Export:** com o dashboard pronto, abra a lista de dashboards → ícone de exportar → salve como `thingsboard/dashboard_semaforo.json` no repositório. Faça o mesmo com o perfil (**Device profiles → Export**, `thingsboard/device_profile_semaforo.json`) e com a rule chain (**Rule chains → Export**, `thingsboard/root_rule_chain.json`).

## 5. RPC aceitos pelo firmware

| Método | Params | Resposta |
|---|---|---|
| `setModo` | `"AUTO"`, `"PISCANTE"`, `"MANUAL"` ou `{"modo":"AUTO"}` | `{"modo":"AUTO"}` |
| `getModo` | — | `{"modo":"AUTO"}` |
| `emergencia` | — | `{"ok":true}` (false se já estiver em emergência) |
| `getStatus` | — | mesmo JSON da telemetria |

## Problemas comuns

- **ESP32 não conecta no MQTT (estado -2):** confira o IP do notebook na rede do hotspot (`ipconfig` / `ip addr`) e libere a porta 1883 no firewall do notebook (no Windows: Firewall do Windows Defender → Regras de entrada → nova regra de porta TCP 1883).
- **Estado 5 (não autorizado):** token errado em `secrets.h`.
- **Nada chega no SQLite:** abra a aba *Debug* do Node-RED e ative o modo debug do nó REST API Call no ThingsBoard para ver o erro.
