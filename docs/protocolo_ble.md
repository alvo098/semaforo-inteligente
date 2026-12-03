# Protocolo Bluetooth (BLE)

- Nome do dispositivo: **ESP32-Grupo01**
- Serviço Nordic UART: `6E400001-B5A3-F393-E0A9-E50E24DCCA9E`
  - RX (celular → ESP32, write): `6E400002-...`
  - TX (ESP32 → celular, notify): `6E400003-...`
- App sugerido: **Serial Bluetooth Terminal** (Android) ou **nRF Connect** / **Bluefruit Connect** (iOS).
- Comandos em texto, sem diferenciar maiúsculas/minúsculas. Cada resposta termina com `\n`.
- Respostas longas chegam em pacotes de 20 bytes (MTU padrão); o app junta tudo.
- Os mesmos comandos funcionam no Monitor Serial (115200), útil para testar sem o celular.

## Comandos que alteram

| Comando | Efeito | Resposta |
|---|---|---|
| `MODO AUTO` | Operação normal: verde para os carros, travessia sob pedido, piscante à noite | `OK MODO=AUTO` |
| `MODO PISCANTE` | Amarelo piscante permanente (manutenção) | `OK MODO=PISCANTE` |
| `MODO MANUAL` | Técnico controla a fase; vai para o vermelho passando pelo amarelo | `OK MODO=MANUAL` |
| `FASE VERDE` / `FASE VERMELHO` | Troca a fase (só no modo MANUAL; verde → vermelho passa pelo amarelo) | `OK FASE=VERDE` |
| `EMERG` | Prioridade para ambulância (saída ou entrada do hospital): fecha a via por 20 s | `OK EMERGENCIA 20s` |
| `VERDE n` | Fixa o tempo mínimo de verde em n segundos (10 a 60), ignorando o potenciômetro | `OK VERDE=25s` |
| `VERDE POT` | Volta a usar o potenciômetro | `OK VERDE=POT (32s)` |

## Comandos de consulta

| Comando | Exemplo de resposta |
|---|---|
| `STATUS` | `MODO=AUTO FASE=VERDE LUZ=72% NOITE=0 POT=40% VERM=0.01V FALHA=0 PEDIDO=1` |
| `CFG` | `VERDE=30s(POT) AMARELO=3s TRAVESSIA=15s EMERG=20s NOITE<25% DIA>35%` |
| `CONT` | `PEDIDOS=14 TRAVESSIAS=12 EMERG=2 FALHAS=1 ESPERA_MEDIA=18.4s` |
| `REDE` | `WIFI=OK IP=192.168.43.57 RSSI=-61 MQTT=OK FILA=0` |
| `AJUDA` | lista de comandos |

## Erros

| Situação | Resposta |
|---|---|
| Comando desconhecido | `ERRO: comando invalido (envie AJUDA)` |
| `MODO` com argumento errado | `ERRO: use MODO AUTO\|PISCANTE\|MANUAL` |
| `FASE` fora do modo MANUAL | `ERRO: FASE so no modo MANUAL` |
| `VERDE` fora de 10–60 | `ERRO: VERDE n com n de 10 a 60, ou VERDE POT` |
| `EMERG` com emergência em curso | `ERRO: emergencia ja em andamento` |
