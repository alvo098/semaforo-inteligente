# Roteiro do vídeo (até 5 minutos)

Gravar a tela do notebook (OBS ou gravador do sistema) e o celular/protoboard com outra câmera,
ou espelhar o celular no notebook (scrcpy no Android). Publicar no YouTube como **não listado** e pôr o link no README e no relatório.

| Tempo | Cena | O que mostrar e falar |
|---|---|---|
| 0:00–0:20 | Abertura | Título, grupo, problema em uma frase: "semáforo em frente a um hospital que fecha a via para a ambulância passar, só para os carros quando o pedestre pede, pisca à noite e avisa quando a lâmpada queima". |
| 0:20–0:50 | Hardware | Protoboard: aponte LED vermelho/amarelo/verde, botão de pedestre, botão de emergência, LDR, potenciômetro e o jumper de medição no GPIO 32. |
| 0:50–1:40 | Sensores e atuadores | Aperte o botão de pedestre → amarelo → vermelho 15 s → verde. Gire o potenciômetro e mostre o `tempoVerde` mudando (Serial ou dashboard). Cubra o LDR → depois de 5 s entra no amarelo piscante, mais fraco; descubra → volta ao verde. |
| 1:40–2:30 | Bluetooth | No app: `STATUS`, `CFG`, `MODO MANUAL`, `FASE VERDE`, `FASE VERMELHO`, `VERDE 20`, `CONT`, `REDE` e um comando inválido (`XYZ` → `ERRO`). Mostre as respostas na tela do celular. |
| 2:30–3:00 | Ambulância e falha | "A ambulância vai sair do hospital": botão de emergência → amarelo → via fecha 20 s. Durante o vermelho, tire o LED vermelho → alarme. |
| 3:00–3:40 | ThingsBoard | Latest telemetry do device chegando; alarme "Lampada vermelha queimada" ativo e depois limpo; botão do dashboard muda o modo para PISCANTE por RPC e o LED reage. |
| 3:40–4:20 | Banco de dados | Node-RED (fluxo) e as consultas no navegador: `localhost:1880/consultas/travessias_hora`, `/espera_dia`, `/tempo_reparo`. Opcional: abrir `semaforo.db` no DB Browser for SQLite. |
| 4:20–4:50 | Painel | Dashboard completo: fase atual, gráficos, botões, lista de alarmes. |
| 4:50–5:00 | Fechamento | Desligue o hotspot por alguns segundos: o semáforo continua; ao religar, `REDE` mostra `MQTT=OK` de novo. |

Dica: grave as cenas separadas e junte depois; é mais fácil refazer só a parte que deu errado.
