#!/usr/bin/env bash
# Envia telemetria e eventos falsos ao ThingsBoard pela API HTTP, para testar
# o caminho ThingsBoard -> Node-RED -> SQLite e o dashboard antes de ligar o ESP32.
# Uso: TB_TOKEN=seu_token ./scripts/testar_sem_esp32.sh
set -euo pipefail
: "${TB_TOKEN:?defina TB_TOKEN com o token do device}"
TB="${TB_URL:-http://localhost:8080}"
enviar() { curl -s -o /dev/null -w "%{http_code} $1\n" -H "Content-Type: application/json" -d "$1" "$TB/api/v1/$TB_TOKEN/telemetry"; }

enviar '{"modo":"AUTO","modoNum":0,"fase":"VERDE","faseNum":0,"luz":72,"pot":40,"tempoVerde":30,"vVermelho":0.02,"falhaVermelho":false,"noite":false,"piscante":false,"emergencia":false,"pedidoPendente":false,"pedidos":1,"travessias":0,"emergencias":0,"falhas":0,"rssi":-58}'
enviar '{"evento":"travessia","valor":12.4,"detalhe":"espera_s","origem":"pedestre"}'
enviar '{"modo":"AUTO","modoNum":0,"fase":"VERMELHO","faseNum":2,"luz":72,"pot":40,"tempoVerde":30,"vVermelho":3.21,"falhaVermelho":true,"noite":false,"piscante":false,"emergencia":false,"pedidoPendente":false,"pedidos":1,"travessias":1,"emergencias":0,"falhas":1,"rssi":-58}'
enviar '{"evento":"falha","valor":3.21,"detalhe":"lampada vermelha queimada","origem":"sensor"}'
echo "Confira: alarme no ThingsBoard e linhas em http://localhost:1880/consultas/ultimas_leituras"
