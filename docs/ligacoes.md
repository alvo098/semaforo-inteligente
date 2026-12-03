# Esquema de ligação

Todos os GNDs juntos no GND do ESP32. Nenhum pino recebe 5 V.
Retire o jumper GPIO 25 → GPIO 33 da atividade anterior.

```
LED vermelho : GPIO18 ──[330Ω]──●── anodo LED ── catodo ── GND
                                 └──────────────────────── GPIO32 (mede a tensão no LED)
LED verde    : GPIO19 ──[330Ω]── anodo LED ── catodo ── GND
LED amarelo  : GPIO22 ──[330Ω]── anodo LED ── catodo ── GND   (PWM)

Botão pedestre   : GPIO4  ── botão ── GND   (pull-up interno, interrupção na descida)
Botão emergência : GPIO23 ── botão ── GND   (pull-up interno)

LDR          : 3V3 ── LDR ──●── [10kΩ] ── GND
                            └── GPIO35
Potenciômetro: 3V3 ── extremo │ cursor ── GPIO34 │ extremo ── GND
```

## Por que funciona a detecção de lâmpada queimada

Com o vermelho aceso e o LED bom, o ponto entre o resistor e o LED fica na tensão direta do LED (~1,8 a 2,0 V).
Se o LED abre (queimado ou retirado), não passa corrente e o ponto sobe para ~3,3 V.
O firmware só avalia com o vermelho aceso há mais de 200 ms e considera normal a faixa de 0,6 a 2,7 V
(a faixa também cobre a montagem com o resistor do lado do GND, em que o LED aberto leva o ponto a 0 V).
São 5 leituras seguidas fora da faixa para confirmar a falha (~0,5 s) e 5 dentro para confirmar o reparo.

**Para simular na demonstração:** durante a fase vermelha, tire o LED vermelho da protoboard.

## Pinos e ADC

As entradas analógicas (32, 34, 35) estão no ADC1, porque o ADC2 não funciona junto com o Wi-Fi.
Se o LDR estiver ligado ao contrário (LDR no GND), mude `LDR_INVERTIDO` para `true` no firmware.
