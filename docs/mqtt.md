# MQTT (ThingsBoard)

- Broker: o do próprio ThingsBoard, `<IP do notebook>:1883` (sem Aedes).
- Autenticação: usuário = token de acesso do device, sem senha. Client ID: `semaforo-grupo01`.
- Reconexão: Wi-Fi a cada 15 s e MQTT a cada 5 s, sem travar o semáforo. Sem rede, o semáforo continua funcionando e guarda até 10 eventos para enviar quando voltar.

| Tópico | Sentido | Quando | Conteúdo |
|---|---|---|---|
| `v1/devices/me/telemetry` | ESP32 → TB | a cada 10 s e a cada mudança de fase/evento | estado (abaixo) |
| `v1/devices/me/telemetry` | ESP32 → TB | a cada evento | evento (abaixo) |
| `v1/devices/me/attributes` | ESP32 → TB | ao conectar | `{"firmware":"1.0.0","grupo":"01","ip":"..."}` |
| `v1/devices/me/rpc/request/+` | TB → ESP32 | comando do dashboard | `{"method":"setModo","params":"PISCANTE"}` |
| `v1/devices/me/rpc/response/{id}` | ESP32 → TB | resposta ao RPC | `{"modo":"PISCANTE"}` |

## Telemetria de estado

```json
{"modo":"AUTO","modoNum":0,"fase":"VERDE","faseNum":0,"luz":72,"pot":40,"tempoVerde":30,
 "vVermelho":0.01,"falhaVermelho":false,"noite":false,"piscante":false,"emergencia":false,
 "pedidoPendente":false,"pedidos":14,"travessias":12,"emergencias":2,"falhas":1,"rssi":-61}
```

| Chave | Unidade / valores |
|---|---|
| `modo`, `modoNum` | AUTO=0, PISCANTE=1, MANUAL=2 |
| `fase`, `faseNum` | VERDE=0, AMARELO=1, VERMELHO=2, PISCANTE=3 |
| `luz` | % de luz ambiente (LDR, média de 16 amostras) |
| `pot`, `tempoVerde` | % do potenciômetro e tempo mínimo de verde em segundos (10 a 60) |
| `vVermelho` | tensão no LED vermelho em volts (calibrada pelo ADC) |
| `falhaVermelho`, `noite`, `piscante`, `emergencia`, `pedidoPendente` | booleanos |
| `pedidos`, `travessias`, `emergencias`, `falhas` | contadores desde que a placa ligou |
| `rssi` | dBm |

## Eventos

```json
{"evento":"travessia","valor":12.4,"detalhe":"espera_s","origem":"pedestre"}
```

| `evento` | `valor` | `origem` |
|---|---|---|
| `travessia` | espera do pedestre (s) | pedestre |
| `emergencia` | duração (20 s) | botao, ble, rpc |
| `falha` / `reparo` | tensão no LED (V) | sensor |
| `modo` | número do modo | ble, rpc |
| `noite` / `dia` | luz (%) | ldr |
