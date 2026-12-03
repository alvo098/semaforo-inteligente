/*
 * Semáforo Inteligente com Botão de Pedestre e Detecção de Falha
 * Grupo 01: Álvaro e Igor
 * Sistemas Embarcados e Prototipação - Prof. Emmanuel Andrade - POLI/UPE
 *
 * - Abre a travessia quando o pedestre pede (botão com interrupção).
 * - Entra no amarelo piscante à noite (LDR) e volta sozinho de dia.
 * - Dá prioridade para ambulância (botão, Bluetooth ou RPC do ThingsBoard): via fechada por 20 s.
 * - Detecta lâmpada vermelha queimada pela tensão no LED (GPIO 32).
 * - Bluetooth BLE (Nordic UART) para o técnico no local.
 * - Wi-Fi + MQTT para o ThingsBoard, com reconexão automática. Sem Wi-Fi o semáforo segue funcionando.
 *
 * Reaproveita da atividade anterior (ESP32_BLE_IO.ino): o serviço BLE Nordic UART,
 * a interrupção com debounce e a estrutura sem delay().
 *
 * Bibliotecas: PubSubClient (Nick O'Leary) e ArduinoJson 7.x.
 * Placa: ESP32 Dev Module. Partition Scheme: "Huge APP (3MB No OTA/1MB SPIFFS)".
 */

#include <Arduino.h>
#include <WiFi.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <BLEDevice.h>
#include <BLEServer.h>
#include <BLEUtils.h>
#include <BLE2902.h>

#if __has_include("secrets.h")
#include "secrets.h"
#else
#error "Crie o arquivo secrets.h a partir de secrets_example.h (credenciais ficam fora do repositorio)"
#endif

#ifndef ESP_ARDUINO_VERSION_MAJOR
#define ESP_ARDUINO_VERSION_MAJOR 2
#endif

// ---------------------------------------------------------------- Pinos
const uint8_t PINO_VERMELHO   = 18;  // saída digital: fase vermelha
const uint8_t PINO_VERDE      = 19;  // saída digital: fase verde
const uint8_t PINO_PEDESTRE   = 4;   // entrada digital com interrupção
const uint8_t PINO_EMERGENCIA = 23;  // entrada digital (polling com debounce)
const uint8_t PINO_AMARELO    = 22;  // saída PWM
const uint8_t PINO_LDR        = 35;  // entrada analógica (ADC1)
const uint8_t PINO_POT        = 34;  // entrada analógica (ADC1)
const uint8_t PINO_V_VERMELHO = 32;  // entrada analógica (ADC1): tensão no LED vermelho

// ---------------------------------------------------------------- Tempos (ms)
const unsigned long DEBOUNCE_MS          = 50;
const unsigned long AMARELO_MS           = 3000;
const unsigned long TRAVESSIA_MS         = 15000;
const unsigned long EMERGENCIA_MS        = 20000;
const unsigned long PISCA_MS             = 500;
const unsigned long LEITURA_SENSORES_MS  = 100;
const unsigned long CONFIRMA_NOITE_MS    = 5000;
const unsigned long TELEMETRIA_MS        = 10000;
const unsigned long RETENTA_WIFI_MS      = 15000;
const unsigned long RETENTA_MQTT_MS      = 5000;
const unsigned long BLE_TX_INTERVALO_MS  = 15;
const unsigned long ESTABILIZA_LED_MS    = 200;

// ---------------------------------------------------------------- Ajustes
const int   TEMPO_VERDE_MIN_S   = 10;
const int   TEMPO_VERDE_MAX_S   = 60;
const int   LIMIAR_NOITE_ENTRA  = 25;     // % de luz abaixo do qual entra no modo noturno
const int   LIMIAR_NOITE_SAI    = 35;     // % de luz acima do qual volta ao modo dia (histerese)
const bool  LDR_INVERTIDO       = false;  // true se o LDR estiver ligado ao GND (mais luz = menos tensão)
const int   AMOSTRAS_ADC        = 16;     // média de amostras por leitura
const float V_LED_MIN           = 0.6;    // faixa de tensão normal no LED vermelho aceso (V)
const float V_LED_MAX           = 2.7;
const int   LEITURAS_CONFIRMA   = 5;      // leituras seguidas para confirmar falha/reparo (~0,5 s)
const int   PWM_FREQ            = 5000;
const int   PWM_RESOLUCAO       = 8;
const int   PWM_CANAL           = 0;      // usado só no core 2.x
const int   BRILHO_MIN_PCT      = 25;     // brilho do amarelo no escuro
const size_t BLE_PACOTE         = 20;     // bytes por notificação (MTU padrão)
const int   FILA_EVENTOS_MAX    = 10;     // eventos guardados enquanto o MQTT está fora

// ---------------------------------------------------------------- BLE (Nordic UART)
#define NOME_BLE      "ESP32-Grupo01"
#define UUID_SERVICO  "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define UUID_RX       "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"
#define UUID_TX       "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"

// ---------------------------------------------------------------- MQTT (ThingsBoard)
#define CLIENTE_MQTT      "semaforo-grupo01"
#define TOPICO_TELEMETRIA "v1/devices/me/telemetry"
#define TOPICO_ATRIBUTOS  "v1/devices/me/attributes"
#define TOPICO_RPC_REQ    "v1/devices/me/rpc/request/+"
#define TOPICO_RPC_RESP   "v1/devices/me/rpc/response/"
#define VERSAO_FIRMWARE   "1.0.0"

// ---------------------------------------------------------------- Estados
enum Modo  { MODO_AUTO, MODO_PISCANTE, MODO_MANUAL };
enum Fase  { FASE_VERDE, FASE_AMARELO, FASE_VERMELHO, FASE_PISCANTE };
enum Motivo { MOTIVO_NENHUM, MOTIVO_TRAVESSIA, MOTIVO_EMERGENCIA, MOTIVO_MANUAL };

const char* NOMES_MODO[]   = { "AUTO", "PISCANTE", "MANUAL" };
const char* NOMES_FASE[]   = { "VERDE", "AMARELO", "VERMELHO", "PISCANTE" };
const char* NOMES_MOTIVO[] = { "-", "TRAVESSIA", "EMERGENCIA", "MANUAL" };

Modo   modo   = MODO_AUTO;
Fase   fase   = FASE_VERDE;
Motivo motivo = MOTIVO_NENHUM;       // por que a via está (ou vai ficar) fechada
unsigned long inicioFase     = 0;
unsigned long duracaoVermelho = 0;   // 0 = sem fim (modo manual)

bool pedidoPendente = false;
unsigned long instantePedido = 0;
bool emergenciaPendente = false;

// Sensores
int   luzPct = 100;
int   potPct = 0;
float vVermelho = 0;
int   tempoVerdeS = 30;
bool  tempoVerdeFixo = false;         // true quando definido por "VERDE n"
int   tempoVerdeFixoS = 30;
bool  noite = false;
unsigned long inicioCondicaoNoite = 0;

// Falha da lâmpada vermelha
bool falhaVermelho = false;
int  contAnormal = 0;
int  contNormal  = 0;

// Contadores
unsigned long contPedidos = 0;
unsigned long contTravessias = 0;
unsigned long contEmergencias = 0;
unsigned long contFalhas = 0;
float somaEsperaS = 0;
float ultimaEsperaS = 0;

// Piscante
bool amareloAceso = false;
unsigned long ultimoPisca = 0;

// Botões
volatile bool flagPedestre = false;
volatile unsigned long ultimoIsrPedestre = 0;
int estadoEmergencia = HIGH;
int leituraAnteriorEmergencia = HIGH;
unsigned long mudancaEmergencia = 0;

// BLE
BLECharacteristic* caracteristicaTx = nullptr;
bool bleConectado = false;
bool reiniciarAnuncio = false;
volatile bool comandoBlePronto = false;
char bufferComandoBle[64];
String filaTxBle;
unsigned long ultimoTxBle = 0;
bool respostaParaBle = false;

// Rede
WiFiClient wifiClient;
PubSubClient mqtt(wifiClient);
unsigned long ultimaTentativaWifi = 0;
unsigned long ultimaTentativaMqtt = 0;
unsigned long ultimaTelemetria = 0;
bool publicarAgora = false;
String filaEventos[FILA_EVENTOS_MAX];
int inicioFila = 0;
int tamanhoFila = 0;

// Temporizadores gerais
unsigned long ultimaLeitura = 0;
String bufferSerial;

// Protótipos (funções usadas antes de serem definidas)
void verificarNoite();
void verificarLampadaVermelha();

// ================================================================= Utilidades

// Interrupção do botão de pedestre: só marca a flag (debounce de 50 ms).
void IRAM_ATTR isrPedestre() {
  unsigned long agora = millis();
  if (agora - ultimoIsrPedestre >= DEBOUNCE_MS) {
    ultimoIsrPedestre = agora;
    flagPedestre = true;
  }
}

// Escreve o brilho do LED amarelo (compatível com core 2.x e 3.x).
void escreverAmarelo(int valor) {
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PINO_AMARELO, valor);
#else
  ledcWrite(PWM_CANAL, valor);
#endif
}

// Média de várias leituras do ADC (valor bruto 0-4095).
int mediaAdc(uint8_t pino) {
  long soma = 0;
  for (int i = 0; i < AMOSTRAS_ADC; i++) soma += analogRead(pino);
  return soma / AMOSTRAS_ADC;
}

// Média de várias leituras calibradas em milivolts.
int mediaMilivolts(uint8_t pino) {
  long soma = 0;
  for (int i = 0; i < AMOSTRAS_ADC; i++) soma += analogReadMilliVolts(pino);
  return soma / AMOSTRAS_ADC;
}

// Brilho do amarelo proporcional à luz ambiente (mais escuro = mais fraco).
int brilhoAmarelo() {
  int pct = map(luzPct, 0, 100, BRILHO_MIN_PCT, 100);
  return (pct * 255) / 100;
}

// Tempo de verde em segundos: valor fixo (BLE) ou do potenciômetro.
int calcularTempoVerde() {
  if (tempoVerdeFixo) return tempoVerdeFixoS;
  return TEMPO_VERDE_MIN_S + (potPct * (TEMPO_VERDE_MAX_S - TEMPO_VERDE_MIN_S) + 50) / 100;
}

// Envia uma resposta para o Serial e, se o comando veio do celular, para o BLE.
void responder(const String& msg) {
  Serial.println(msg);
  if (respostaParaBle && bleConectado && filaTxBle.length() < 1024) {
    filaTxBle += msg + "\n";
  }
}

// ================================================================= MQTT

// Publica (ou guarda na fila) uma mensagem de evento.
void enfileirarOuPublicar(const String& json) {
  if (mqtt.connected() && mqtt.publish(TOPICO_TELEMETRIA, json.c_str())) return;
  int pos = (inicioFila + tamanhoFila) % FILA_EVENTOS_MAX;
  if (tamanhoFila == FILA_EVENTOS_MAX) {           // fila cheia: descarta o mais antigo
    inicioFila = (inicioFila + 1) % FILA_EVENTOS_MAX;
    tamanhoFila--;
  }
  filaEventos[pos] = json;
  tamanhoFila++;
}

// Envia os eventos guardados enquanto a rede estava fora.
void esvaziarFilaEventos() {
  while (tamanhoFila > 0 && mqtt.connected()) {
    if (!mqtt.publish(TOPICO_TELEMETRIA, filaEventos[inicioFila].c_str())) break;
    filaEventos[inicioFila] = "";
    inicioFila = (inicioFila + 1) % FILA_EVENTOS_MAX;
    tamanhoFila--;
  }
}

// Registra um evento (pedestre, emergência, falha...) e manda ao ThingsBoard.
void publicarEvento(const char* tipo, float valor, const String& detalhe, const char* origem) {
  JsonDocument doc;
  doc["evento"] = tipo;
  doc["valor"] = valor;
  doc["detalhe"] = detalhe;
  doc["origem"] = origem;
  String json;
  serializeJson(doc, json);
  Serial.println("[EVENTO] " + json);
  enfileirarOuPublicar(json);
  publicarAgora = true;
}

// Monta o JSON com o estado atual (usado na telemetria e no RPC getStatus).
void montarEstado(JsonDocument& doc) {
  doc["modo"] = NOMES_MODO[modo];
  doc["modoNum"] = (int)modo;
  doc["fase"] = NOMES_FASE[fase];
  doc["faseNum"] = (int)fase;
  doc["luz"] = luzPct;
  doc["pot"] = potPct;
  doc["tempoVerde"] = tempoVerdeS;
  doc["vVermelho"] = roundf(vVermelho * 100) / 100.0;
  doc["falhaVermelho"] = falhaVermelho;
  doc["noite"] = noite;
  doc["piscante"] = (fase == FASE_PISCANTE);
  doc["emergencia"] = (motivo == MOTIVO_EMERGENCIA);
  doc["pedidoPendente"] = pedidoPendente;
  doc["pedidos"] = contPedidos;
  doc["travessias"] = contTravessias;
  doc["emergencias"] = contEmergencias;
  doc["falhas"] = contFalhas;
  doc["rssi"] = WiFi.RSSI();
}

// Publica a telemetria periódica.
void publicarTelemetria() {
  if (!mqtt.connected()) return;
  JsonDocument doc;
  montarEstado(doc);
  String json;
  serializeJson(doc, json);
  mqtt.publish(TOPICO_TELEMETRIA, json.c_str());
}

// Publica atributos fixos do device (versão, grupo).
void publicarAtributos() {
  JsonDocument doc;
  doc["firmware"] = VERSAO_FIRMWARE;
  doc["grupo"] = "01";
  doc["ip"] = WiFi.localIP().toString();
  String json;
  serializeJson(doc, json);
  mqtt.publish(TOPICO_ATRIBUTOS, json.c_str());
}

// ================================================================= Lógica do semáforo

// Liga/desliga os LEDs conforme a fase.
void aplicarSaidas() {
  digitalWrite(PINO_VERMELHO, fase == FASE_VERMELHO ? HIGH : LOW);
  digitalWrite(PINO_VERDE,    fase == FASE_VERDE    ? HIGH : LOW);
  if (fase == FASE_AMARELO) {
    escreverAmarelo(brilhoAmarelo());
  } else if (fase == FASE_PISCANTE) {
    amareloAceso = true;
    ultimoPisca = millis();
    escreverAmarelo(brilhoAmarelo());
  } else {
    escreverAmarelo(0);
  }
}

// Troca de fase, reinicia o cronômetro e avisa o ThingsBoard.
void mudarFase(Fase nova) {
  fase = nova;
  inicioFase = millis();
  contAnormal = 0;
  contNormal = 0;
  aplicarSaidas();
  publicarAgora = true;
  Serial.printf("[FASE] %s (motivo %s, modo %s)\n", NOMES_FASE[fase], NOMES_MOTIVO[motivo], NOMES_MODO[modo]);
}

// Começa o amarelo que leva ao vermelho pelo motivo indicado.
void iniciarAmarelo(Motivo m) {
  motivo = m;
  mudarFase(FASE_AMARELO);
}

// Entra no vermelho e define por quanto tempo a via fica fechada.
void entrarVermelho(Motivo m) {
  motivo = m;
  if (m == MOTIVO_TRAVESSIA) {
    duracaoVermelho = TRAVESSIA_MS;
    ultimaEsperaS = (millis() - instantePedido) / 1000.0;
    somaEsperaS += ultimaEsperaS;
    contTravessias++;
    pedidoPendente = false;
    publicarEvento("travessia", ultimaEsperaS, "espera_s", "pedestre");
  } else if (m == MOTIVO_EMERGENCIA) {
    duracaoVermelho = EMERGENCIA_MS;
    emergenciaPendente = false;
  } else {
    duracaoVermelho = 0;   // manual: fica até novo comando
  }
  mudarFase(FASE_VERMELHO);
}

// Fase de repouso do modo atual (para onde voltar depois do vermelho).
void irParaFasePadrao() {
  if (modo == MODO_MANUAL) {
    entrarVermelho(MOTIVO_MANUAL);
  } else if (modo == MODO_PISCANTE || noite) {
    motivo = MOTIVO_NENHUM;
    mudarFase(FASE_PISCANTE);
  } else {
    motivo = MOTIVO_NENHUM;
    mudarFase(FASE_VERDE);
  }
}

// Máquina de estados: decide a próxima fase sem usar delay().
void atualizarSemaforo() {
  unsigned long decorrido = millis() - inicioFase;

  switch (fase) {
    case FASE_VERDE:
      if (emergenciaPendente) {
        iniciarAmarelo(MOTIVO_EMERGENCIA);
      } else if (modo == MODO_AUTO && noite) {
        mudarFase(FASE_PISCANTE);
      } else if (modo == MODO_AUTO && pedidoPendente && decorrido >= (unsigned long)tempoVerdeS * 1000UL) {
        iniciarAmarelo(MOTIVO_TRAVESSIA);
      }
      break;

    case FASE_PISCANTE:
      if (emergenciaPendente) {
        iniciarAmarelo(MOTIVO_EMERGENCIA);
      } else if (modo == MODO_AUTO && !noite) {
        mudarFase(FASE_VERDE);
      } else if (modo == MODO_AUTO && pedidoPendente) {
        iniciarAmarelo(MOTIVO_TRAVESSIA);   // à noite o pedestre é atendido na hora
      }
      break;

    case FASE_AMARELO:
      if (decorrido >= AMARELO_MS) entrarVermelho(motivo);
      break;

    case FASE_VERMELHO:
      if (emergenciaPendente && motivo != MOTIVO_EMERGENCIA) {
        entrarVermelho(MOTIVO_EMERGENCIA);  // já está fechado: só estende para 20 s
      } else if (duracaoVermelho > 0 && decorrido >= duracaoVermelho) {
        irParaFasePadrao();
      }
      break;
  }
}

// Faz o amarelo piscar a 1 Hz quando a fase é PISCANTE.
void atualizarPiscante() {
  if (fase != FASE_PISCANTE) return;
  if (millis() - ultimoPisca >= PISCA_MS) {
    ultimoPisca = millis();
    amareloAceso = !amareloAceso;
    escreverAmarelo(amareloAceso ? brilhoAmarelo() : 0);
  }
}

// Trata um pedido de travessia vindo do botão.
void processarPedido() {
  contPedidos++;
  if (modo != MODO_AUTO) {
    Serial.println("[PEDESTRE] pedido registrado, mas o modo nao e AUTO");
    return;
  }
  if (fase == FASE_VERMELHO || (fase == FASE_AMARELO && motivo == MOTIVO_TRAVESSIA)) {
    Serial.println("[PEDESTRE] travessia ja em andamento");
    return;
  }
  if (!pedidoPendente) {
    pedidoPendente = true;
    instantePedido = millis();
    publicarAgora = true;
    Serial.println("[PEDESTRE] pedido de travessia");
  }
}

// Pede prioridade para ambulância (botão, BLE ou RPC).
bool solicitarEmergencia(const char* origem) {
  if (emergenciaPendente || motivo == MOTIVO_EMERGENCIA) return false;
  emergenciaPendente = true;
  contEmergencias++;
  publicarEvento("emergencia", EMERGENCIA_MS / 1000, "via fechada", origem);
  return true;
}

// Muda o modo de operação e leva o semáforo para a fase certa.
void definirModo(Modo novo, const char* origem) {
  if (novo == modo) return;
  modo = novo;
  pedidoPendente = false;
  publicarEvento("modo", (float)novo, NOMES_MODO[novo], origem);

  bool emTransicao = (motivo == MOTIVO_EMERGENCIA || motivo == MOTIVO_TRAVESSIA) &&
                     (fase == FASE_AMARELO || fase == FASE_VERMELHO);
  if (emTransicao) return;  // termina a travessia/emergência e depois segue o novo modo

  if (modo == MODO_MANUAL) {
    if (fase == FASE_VERDE || fase == FASE_PISCANTE) iniciarAmarelo(MOTIVO_MANUAL);
    else entrarVermelho(MOTIVO_MANUAL);
  } else {
    irParaFasePadrao();
  }
}

// ================================================================= Sensores

// Lê LDR, potenciômetro e tensão no LED vermelho; trata noite e falha.
void lerSensores() {
  int bruto = mediaAdc(PINO_LDR);
  luzPct = (bruto * 100) / 4095;
  if (LDR_INVERTIDO) luzPct = 100 - luzPct;

  potPct = (mediaAdc(PINO_POT) * 100) / 4095;
  tempoVerdeS = calcularTempoVerde();
  vVermelho = mediaMilivolts(PINO_V_VERMELHO) / 1000.0;

  verificarNoite();
  verificarLampadaVermelha();
}

// Liga/desliga o modo noturno com histerese e confirmação de 5 s.
void verificarNoite() {
  bool condicao = noite ? (luzPct > LIMIAR_NOITE_SAI) : (luzPct < LIMIAR_NOITE_ENTRA);
  if (!condicao) {
    inicioCondicaoNoite = 0;
    return;
  }
  if (inicioCondicaoNoite == 0) inicioCondicaoNoite = millis();
  if (millis() - inicioCondicaoNoite >= CONFIRMA_NOITE_MS) {
    noite = !noite;
    inicioCondicaoNoite = 0;
    publicarEvento(noite ? "noite" : "dia", luzPct, "luz_pct", "ldr");
  }
}

// Com o vermelho aceso, tensão fora da faixa normal indica LED aberto (queimado).
void verificarLampadaVermelha() {
  if (fase != FASE_VERMELHO || millis() - inicioFase < ESTABILIZA_LED_MS) {
    contAnormal = 0;
    contNormal = 0;
    return;
  }
  bool anormal = (vVermelho < V_LED_MIN || vVermelho > V_LED_MAX);
  if (anormal) {
    contNormal = 0;
    if (++contAnormal >= LEITURAS_CONFIRMA && !falhaVermelho) {
      falhaVermelho = true;
      contFalhas++;
      publicarEvento("falha", vVermelho, "lampada vermelha queimada", "sensor");
    }
  } else {
    contAnormal = 0;
    if (++contNormal >= LEITURAS_CONFIRMA && falhaVermelho) {
      falhaVermelho = false;
      publicarEvento("reparo", vVermelho, "lampada vermelha normal", "sensor");
    }
  }
}

// Debounce do botão de emergência por polling (o de pedestre usa interrupção).
void lerBotaoEmergencia() {
  int leitura = digitalRead(PINO_EMERGENCIA);
  if (leitura != leituraAnteriorEmergencia) {
    leituraAnteriorEmergencia = leitura;
    mudancaEmergencia = millis();
  }
  if (millis() - mudancaEmergencia >= DEBOUNCE_MS && leitura != estadoEmergencia) {
    estadoEmergencia = leitura;
    if (estadoEmergencia == LOW) solicitarEmergencia("botao");
  }
}

// ================================================================= Comandos (BLE e Serial)

// Texto de STATUS.
String textoStatus() {
  char buf[160];
  snprintf(buf, sizeof(buf), "MODO=%s FASE=%s LUZ=%d%% NOITE=%d POT=%d%% VERM=%.2fV FALHA=%d PEDIDO=%d",
           NOMES_MODO[modo], NOMES_FASE[fase], luzPct, noite, potPct, vVermelho, falhaVermelho, pedidoPendente);
  return String(buf);
}

// Interpreta um comando de texto e responde OK/ERRO.
void processarComando(String cmd) {
  cmd.trim();
  cmd.toUpperCase();
  if (cmd.length() == 0) return;

  if (cmd == "STATUS") {
    responder(textoStatus());
  } else if (cmd == "CFG") {
    char buf[160];
    snprintf(buf, sizeof(buf), "VERDE=%ds(%s) AMARELO=%lus TRAVESSIA=%lus EMERG=%lus NOITE<%d%% DIA>%d%%",
             tempoVerdeS, tempoVerdeFixo ? "BLE" : "POT", AMARELO_MS / 1000, TRAVESSIA_MS / 1000,
             EMERGENCIA_MS / 1000, LIMIAR_NOITE_ENTRA, LIMIAR_NOITE_SAI);
    responder(String(buf));
  } else if (cmd == "CONT") {
    float media = contTravessias ? somaEsperaS / contTravessias : 0;
    char buf[160];
    snprintf(buf, sizeof(buf), "PEDIDOS=%lu TRAVESSIAS=%lu EMERG=%lu FALHAS=%lu ESPERA_MEDIA=%.1fs",
             contPedidos, contTravessias, contEmergencias, contFalhas, media);
    responder(String(buf));
  } else if (cmd == "REDE") {
    char buf[160];
    bool wifiOk = WiFi.status() == WL_CONNECTED;
    snprintf(buf, sizeof(buf), "WIFI=%s IP=%s RSSI=%d MQTT=%s FILA=%d",
             wifiOk ? "OK" : "OFF", WiFi.localIP().toString().c_str(), wifiOk ? WiFi.RSSI() : 0,
             mqtt.connected() ? "OK" : "OFF", tamanhoFila);
    responder(String(buf));
  } else if (cmd.startsWith("MODO ")) {
    String arg = cmd.substring(5);
    if (arg == "AUTO") definirModo(MODO_AUTO, "ble");
    else if (arg == "PISCANTE") definirModo(MODO_PISCANTE, "ble");
    else if (arg == "MANUAL") definirModo(MODO_MANUAL, "ble");
    else { responder("ERRO: use MODO AUTO|PISCANTE|MANUAL"); return; }
    responder("OK MODO=" + arg);
  } else if (cmd.startsWith("FASE ")) {
    String arg = cmd.substring(5);
    if (modo != MODO_MANUAL) { responder("ERRO: FASE so no modo MANUAL"); return; }
    if (arg == "VERDE") {
      motivo = MOTIVO_MANUAL;
      mudarFase(FASE_VERDE);
    } else if (arg == "VERMELHO") {
      if (fase == FASE_VERDE) iniciarAmarelo(MOTIVO_MANUAL);   // passa pelo amarelo
      else entrarVermelho(MOTIVO_MANUAL);
    } else { responder("ERRO: use FASE VERDE|VERMELHO"); return; }
    responder("OK FASE=" + arg);
  } else if (cmd == "EMERG") {
    if (solicitarEmergencia("ble")) responder("OK EMERGENCIA 20s");
    else responder("ERRO: emergencia ja em andamento");
  } else if (cmd.startsWith("VERDE ")) {
    String arg = cmd.substring(6);
    if (arg == "POT") {
      tempoVerdeFixo = false;
      tempoVerdeS = calcularTempoVerde();
      responder("OK VERDE=POT (" + String(tempoVerdeS) + "s)");
      return;
    }
    int n = arg.toInt();
    if (n < TEMPO_VERDE_MIN_S || n > TEMPO_VERDE_MAX_S || String(n) != arg) {
      responder("ERRO: VERDE n com n de 10 a 60, ou VERDE POT");
      return;
    }
    tempoVerdeFixo = true;
    tempoVerdeFixoS = n;
    tempoVerdeS = n;
    responder("OK VERDE=" + String(n) + "s");
  } else if (cmd == "AJUDA") {
    responder("MODO AUTO|PISCANTE|MANUAL, FASE VERDE|VERMELHO, EMERG, VERDE n|POT");
    responder("STATUS, CFG, CONT, REDE");
  } else {
    responder("ERRO: comando invalido (envie AJUDA)");
  }
}

// ================================================================= BLE

class ServidorCallbacks : public BLEServerCallbacks {
  void onConnect(BLEServer*) override { bleConectado = true; }
  void onDisconnect(BLEServer*) override {
    bleConectado = false;
    reiniciarAnuncio = true;
  }
};

class RxCallbacks : public BLECharacteristicCallbacks {
  // Roda na task do BLE: só copia o texto; o comando é tratado no loop().
  void onWrite(BLECharacteristic* c) override {
    if (comandoBlePronto) return;
    String valor = String(c->getValue().c_str());
    strncpy(bufferComandoBle, valor.c_str(), sizeof(bufferComandoBle) - 1);
    bufferComandoBle[sizeof(bufferComandoBle) - 1] = '\0';
    comandoBlePronto = true;
  }
};

// Cria o serviço Nordic UART e começa a anunciar.
void iniciarBle() {
  BLEDevice::init(NOME_BLE);
  BLEServer* servidor = BLEDevice::createServer();
  servidor->setCallbacks(new ServidorCallbacks());
  BLEService* servico = servidor->createService(UUID_SERVICO);

  caracteristicaTx = servico->createCharacteristic(UUID_TX, BLECharacteristic::PROPERTY_NOTIFY);
  caracteristicaTx->addDescriptor(new BLE2902());

  BLECharacteristic* rx = servico->createCharacteristic(
      UUID_RX, BLECharacteristic::PROPERTY_WRITE | BLECharacteristic::PROPERTY_WRITE_NR);
  rx->setCallbacks(new RxCallbacks());

  servico->start();
  BLEDevice::getAdvertising()->addServiceUUID(UUID_SERVICO);
  BLEDevice::startAdvertising();
}

// Trata comandos recebidos, envia respostas em pacotes de 20 bytes e reanuncia.
void atualizarBle() {
  if (comandoBlePronto) {
    String cmd = String(bufferComandoBle);
    comandoBlePronto = false;
    respostaParaBle = true;
    Serial.println("[BLE] " + cmd);
    processarComando(cmd);
    respostaParaBle = false;
  }
  if (filaTxBle.length() > 0 && bleConectado && millis() - ultimoTxBle >= BLE_TX_INTERVALO_MS) {
    ultimoTxBle = millis();
    size_t n = min(BLE_PACOTE, (size_t)filaTxBle.length());
    caracteristicaTx->setValue((uint8_t*)filaTxBle.c_str(), n);
    caracteristicaTx->notify();
    filaTxBle.remove(0, n);
  }
  if (!bleConectado && filaTxBle.length() > 0) filaTxBle = "";
  if (reiniciarAnuncio) {
    reiniciarAnuncio = false;
    BLEDevice::startAdvertising();
  }
}

// Lê comandos digitados no Monitor Serial (útil para testar sem o celular).
void atualizarSerial() {
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n' || c == '\r') {
      if (bufferSerial.length()) processarComando(bufferSerial);
      bufferSerial = "";
    } else if (bufferSerial.length() < 63) {
      bufferSerial += c;
    }
  }
}

// ================================================================= RPC do ThingsBoard

// Recebe RPC (setModo, emergencia, getStatus) e responde no tópico de resposta.
void callbackMqtt(char* topico, byte* payload, unsigned int tamanho) {
  String t = String(topico);
  String id = t.substring(t.lastIndexOf('/') + 1);

  JsonDocument req;
  if (deserializeJson(req, payload, tamanho)) return;
  String metodo = req["method"] | "";

  JsonDocument resp;
  if (metodo == "setModo") {
    String arg = req["params"].is<const char*>() ? String((const char*)req["params"])
                                                  : String((const char*)(req["params"]["modo"] | ""));
    arg.toUpperCase();
    if (arg == "AUTO") definirModo(MODO_AUTO, "rpc");
    else if (arg == "PISCANTE") definirModo(MODO_PISCANTE, "rpc");
    else if (arg == "MANUAL") definirModo(MODO_MANUAL, "rpc");
    else { resp["erro"] = "modo invalido"; }
    resp["modo"] = NOMES_MODO[modo];
  } else if (metodo == "getModo") {
    resp["modo"] = NOMES_MODO[modo];
  } else if (metodo == "emergencia") {
    resp["ok"] = solicitarEmergencia("rpc");
  } else if (metodo == "getStatus") {
    montarEstado(resp);
  } else {
    resp["erro"] = "metodo desconhecido";
  }

  String json;
  serializeJson(resp, json);
  mqtt.publish((String(TOPICO_RPC_RESP) + id).c_str(), json.c_str());
  Serial.println("[RPC] " + metodo + " -> " + json);
}

// ================================================================= Rede

// Mantém Wi-Fi e MQTT conectados sem travar o semáforo.
void gerenciarRede() {
  unsigned long agora = millis();
  if (WiFi.status() != WL_CONNECTED) {
    if (agora - ultimaTentativaWifi >= RETENTA_WIFI_MS) {
      ultimaTentativaWifi = agora;
      Serial.println("[WIFI] tentando reconectar...");
      WiFi.reconnect();
    }
    return;
  }
  if (!mqtt.connected()) {
    if (agora - ultimaTentativaMqtt >= RETENTA_MQTT_MS) {
      ultimaTentativaMqtt = agora;
      Serial.print("[MQTT] conectando ao ThingsBoard... ");
      if (mqtt.connect(CLIENTE_MQTT, TB_TOKEN, nullptr)) {
        Serial.println("ok");
        mqtt.subscribe(TOPICO_RPC_REQ);
        publicarAtributos();
        esvaziarFilaEventos();
        publicarTelemetria();
      } else {
        Serial.printf("falhou (estado %d)\n", mqtt.state());
      }
    }
    return;
  }
  mqtt.loop();
  if (publicarAgora || agora - ultimaTelemetria >= TELEMETRIA_MS) {
    publicarAgora = false;
    ultimaTelemetria = agora;
    publicarTelemetria();
  }
}

// ================================================================= setup / loop

void setup() {
  Serial.begin(115200);

  pinMode(PINO_VERMELHO, OUTPUT);
  pinMode(PINO_VERDE, OUTPUT);
  pinMode(PINO_PEDESTRE, INPUT_PULLUP);
  pinMode(PINO_EMERGENCIA, INPUT_PULLUP);
  analogReadResolution(12);

#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcAttach(PINO_AMARELO, PWM_FREQ, PWM_RESOLUCAO);
#else
  ledcSetup(PWM_CANAL, PWM_FREQ, PWM_RESOLUCAO);
  ledcAttachPin(PINO_AMARELO, PWM_CANAL);
#endif

  attachInterrupt(digitalPinToInterrupt(PINO_PEDESTRE), isrPedestre, FALLING);

  lerSensores();
  noite = luzPct < LIMIAR_NOITE_ENTRA;   // já começa no modo certo
  irParaFasePadrao();

  iniciarBle();

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_SENHA);
  ultimaTentativaWifi = millis();

  mqtt.setServer(TB_HOST, TB_PORTA);
  mqtt.setCallback(callbackMqtt);
  mqtt.setBufferSize(768);
  mqtt.setSocketTimeout(2);

  Serial.println("Semaforo inteligente iniciado. Envie AJUDA pelo BLE ou pelo Serial.");
}

void loop() {
  if (flagPedestre) {
    flagPedestre = false;
    processarPedido();
  }
  lerBotaoEmergencia();

  if (millis() - ultimaLeitura >= LEITURA_SENSORES_MS) {
    ultimaLeitura = millis();
    lerSensores();
  }

  atualizarSemaforo();
  atualizarPiscante();
  atualizarBle();
  atualizarSerial();
  gerenciarRede();
}
