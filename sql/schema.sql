-- Banco SQLite do semáforo inteligente (arquivo nodered/data/semaforo.db)
-- Criado automaticamente pelo fluxo do Node-RED na inicialização.

-- Uma linha por telemetria recebida (a cada 10 s e a cada mudança de fase).
CREATE TABLE IF NOT EXISTS leituras (
  id               INTEGER PRIMARY KEY AUTOINCREMENT,
  ts               INTEGER NOT NULL,  -- instante em ms desde 1970 (UTC), vindo do ThingsBoard
  dispositivo      TEXT    NOT NULL,  -- nome do device no ThingsBoard
  modo             TEXT,              -- AUTO, PISCANTE ou MANUAL
  fase             TEXT,              -- VERDE, AMARELO, VERMELHO ou PISCANTE
  luz_pct          INTEGER,           -- luz ambiente medida pelo LDR (0 a 100 %)
  pot_pct          INTEGER,           -- posição do potenciômetro (0 a 100 %)
  tempo_verde_s    INTEGER,           -- tempo mínimo de verde em vigor (10 a 60 s)
  v_vermelho       REAL,              -- tensão medida no LED vermelho (V)
  falha_vermelho   INTEGER,           -- 1 = lâmpada vermelha queimada
  noite            INTEGER,           -- 1 = modo noturno ativo
  pedido_pendente  INTEGER,           -- 1 = pedestre aguardando
  rssi             INTEGER            -- sinal Wi-Fi (dBm)
);

-- Uma linha por evento: travessia, emergencia, falha, reparo, modo, noite, dia.
CREATE TABLE IF NOT EXISTS eventos (
  id           INTEGER PRIMARY KEY AUTOINCREMENT,
  ts           INTEGER NOT NULL,  -- instante em ms desde 1970 (UTC)
  dispositivo  TEXT    NOT NULL,
  tipo         TEXT    NOT NULL,  -- tipo do evento
  valor        REAL,              -- travessia: espera do pedestre (s); falha/reparo: tensão (V); noite/dia: luz (%)
  detalhe      TEXT,              -- texto complementar
  origem       TEXT               -- botao, ble, rpc, pedestre, sensor, ldr
);

CREATE INDEX IF NOT EXISTS idx_leituras_ts    ON leituras (ts);
CREATE INDEX IF NOT EXISTS idx_eventos_tipo_ts ON eventos (tipo, ts);
