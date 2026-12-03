-- Consultas úteis para o órgão de trânsito.
-- Datas convertidas para o horário local (o container do Node-RED usa TZ=America/Recife).

-- 1) Travessias por hora, com a espera média do pedestre
SELECT strftime('%Y-%m-%d %H:00', ts / 1000, 'unixepoch', 'localtime') AS hora,
       COUNT(*)                                                  AS travessias,
       ROUND(AVG(valor), 1)                                      AS espera_media_s
FROM eventos
WHERE tipo = 'travessia'
GROUP BY hora
ORDER BY hora;

-- 2) Tempo de espera do pedestre por dia (média, mínimo e máximo)
SELECT date(ts / 1000, 'unixepoch', 'localtime') AS dia,
       COUNT(*)                                  AS travessias,
       ROUND(AVG(valor), 1)                      AS espera_media_s,
       ROUND(MIN(valor), 1)                      AS espera_min_s,
       ROUND(MAX(valor), 1)                      AS espera_max_s
FROM eventos
WHERE tipo = 'travessia'
GROUP BY dia
ORDER BY dia;

-- 3) Tempo até o reparo de cada falha da lâmpada vermelha (NULL = ainda em falha)
SELECT datetime(f.ts / 1000, 'unixepoch', 'localtime') AS falha_em,
       datetime(r.ts / 1000, 'unixepoch', 'localtime') AS reparo_em,
       ROUND((r.ts - f.ts) / 60000.0, 1)               AS minutos_ate_reparo
FROM eventos f
LEFT JOIN eventos r
       ON r.id = (SELECT e.id FROM eventos e
                  WHERE e.tipo = 'reparo' AND e.dispositivo = f.dispositivo AND e.ts > f.ts
                  ORDER BY e.ts LIMIT 1)
WHERE f.tipo = 'falha'
ORDER BY f.ts;

-- 4) Emergências (ambulância) por origem do acionamento
SELECT origem, COUNT(*) AS emergencias
FROM eventos
WHERE tipo = 'emergencia'
GROUP BY origem
ORDER BY emergencias DESC;

-- 5) Luz ambiente média por hora e se o semáforo esteve no modo noturno
SELECT strftime('%Y-%m-%d %H:00', ts / 1000, 'unixepoch', 'localtime') AS hora,
       ROUND(AVG(luz_pct), 0)                                    AS luz_media_pct,
       MAX(noite)                                                AS teve_noite,
       COUNT(*)                                                  AS leituras
FROM leituras
GROUP BY hora
ORDER BY hora;

-- 6) Últimas 20 leituras (para conferir que os dados estão chegando)
SELECT datetime(ts / 1000, 'unixepoch', 'localtime') AS quando, modo, fase, luz_pct,
       tempo_verde_s, v_vermelho, falha_vermelho
FROM leituras
ORDER BY ts DESC
LIMIT 20;
