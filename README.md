# Divisor de Engrenagem — ESP32

Controlador automático de divisão angular para fresamento de engrenagens, construído com ESP32, display OLED SSD1306 e driver de motor de passo.

---

## Sumário

- [Visão Geral](#visão-geral)
- [Hardware Necessário](#hardware-necessário)
- [Esquema de Ligações](#esquema-de-ligações)
- [Dependências de Software](#dependências-de-software)
- [Como Funciona](#como-funciona)
- [Fluxo de Operação](#fluxo-de-operação)
- [Fórmulas Utilizadas](#fórmulas-utilizadas)
- [Parâmetros Configuráveis](#parâmetros-configuráveis)
- [Tabela de Módulos (ISO 54)](#tabela-de-módulos-iso-54)
- [Referência das Funções](#referência-das-funções)
- [Solução de Problemas](#solução-de-problemas)

---

## Visão Geral

O **Divisor de Engrenagem** automatiza a etapa de indexação angular em tornos e fresadoras. O operador informa o **módulo (M)** e o **número de dentes (Z)** da engrenagem desejada; o sistema calcula quantos passos o motor de passo deve girar entre cada dente e controla o eixo divisor com precisão. O progresso é exibido em tempo real num display OLED de 128 × 64 pixels.

```
┌─────────────┐     I²C      ┌──────────────────┐
│  ESP32      │─────────────▶│  OLED SSD1306     │
│             │              │  128 × 64 px      │
│  GPIO 3 ───▶│─── STEP ───▶ ┤                   │
│  GPIO 4 ───▶│─── DIR  ───▶ │  Driver de Passo  │──▶ Motor de Passo
│             │              └──────────────────┘
│  GPIO 10 ◀──│─── btEsq
│  GPIO 21 ◀──│─── btMed
│  GPIO 20 ◀──│─── btDir
└─────────────┘
```

---

## Hardware Necessário

| Componente | Especificação |
|---|---|
| Microcontrolador | ESP32 (qualquer variante com GPIO suficientes) |
| Display | OLED SSD1306 — 128×64 px, interface I²C, endereço 0x3C |
| Driver de passo | A4988, DRV8825 ou compatível (STEP/DIR) |
| Motor de passo | NEMA 17 ou similar; configure `ppv` conforme micro-stepping |
| Botões | 3× botão táctil normalmente aberto (NA) |
| Fonte | 5 V para ESP32; tensão adequada ao motor conforme driver |

---

## Esquema de Ligações

| Sinal | Pino ESP32 | Destino |
|---|---|---|
| STEP | GPIO 3 | Pino STEP do driver |
| DIR | GPIO 4 | Pino DIR do driver |
| SDA (I²C) | GPIO 8 | Pino SDA do display OLED |
| SCL (I²C) | GPIO 9 | Pino SCL do display OLED |
| Botão Esquerdo | GPIO 10 | Entre GPIO e GND (ativo em HIGH*) |
| Botão Meio | GPIO 21 | Entre GPIO e GND (ativo em HIGH*) |
| Botão Direito | GPIO 20 | Entre GPIO e GND (ativo em HIGH*) |

> \* Os botões foram configurados como `INPUT` puro (sem pull-up interno). O circuito externo deve fornecer pull-down (resistor de 10 kΩ para GND) para que o pino leia LOW em repouso e HIGH ao pressionar.

---

## Dependências de Software

Instale as bibliotecas a seguir pela **Arduino IDE → Gerenciar Bibliotecas**:

| Biblioteca | Versão testada | Autor |
|---|---|---|
| `Adafruit SSD1306` | ≥ 2.5 | Adafruit |
| `Adafruit GFX Library` | ≥ 1.11 | Adafruit |
| `Wire` | nativa | Arduino / Espressif |

Selecione a placa **"ESP32 Dev Module"** (ou equivalente) no menu **Ferramentas → Placa**.

---

## Como Funciona

### Motor de Passo e Divisão Angular

Um motor de passo avança em incrementos fixos chamados **passos**. A variável `ppv` (passos por volta) representa quantos pulsos são necessários para o eixo divisor dar uma volta completa de 360°.

Para fresar **Z** dentes igualmente espaçados, basta dividir a volta em **Z** partes iguais:

```
passos por dente (a) = ppv / Z
```

A função `gira()` envia exatamente `a` pulsos ao driver a cada chamada, garantindo que o eixo avance precisamente 360°/Z entre os dentes.

### Interface de Usuário

Três botões controlam toda a navegação:

| Botão | Símbolo | Ação em seleção | Ação em usinagem |
|---|---|---|---|
| Esquerdo (btEsq) | `−` / Cancela | Diminui valor | Recua 1 dente |
| Meio (btMed) | OK | Confirma seleção | Ignorado |
| Direito (btDir) | `+` / Avança | Aumenta valor | Avança 1 dente |

### Debounce por Software

Botões mecânicos geram múltiplos pulsos elétricos num único pressionamento (fenômeno chamado *bouncing*). A função `botao_estavel()` resolve isso monitorando o pino por 40 ms consecutivos: só considera a pressão válida se o pino permanecer em HIGH durante toda essa janela.

---

## Fluxo de Operação

```
LIGA O SISTEMA
      │
      ▼
┌─────────────────────┐
│  Selecionar Módulo  │  ← btEsq/btDir navegam; btMed confirma
│  (tabM[], ISO 54)   │
└────────┬────────────┘
         │
         ▼
┌─────────────────────┐
│  Selecionar Dentes  │  ← btEsq/btDir ajustam Z (1..100); btMed confirma
│  Z = 1 a 100        │
└────────┬────────────┘
         │
         ▼
┌──────────────────────────────────┐
│  Calcular Parâmetros             │
│  a  = ppv / Z  (passos/dente)    │
│  De = M × (Z+2)  (diâm. externo) │
│  H  = 2,166 × M  (profundidade)  │
└────────┬─────────────────────────┘
         │
         ▼
┌─────────────────────┐     btEsq/btDir
│  Confirmar          │──────────────────▶ Reinicia do início
│  Parâmetros         │
└────────┬────────────┘  btMed
         │
         ▼
┌──────────────────────────────┐
│  Usinagem Dente a Dente      │
│  btDir → gira(1) + cont++    │
│  btEsq → gira(0) + cont--   │
│  Exibe: "cont+1 / Z"         │
└────────┬─────────────────────┘
         │  cont == Z
         ▼
┌─────────────────────┐
│  Processo Encerrado │  → exibe por 4 s
└────────┬────────────┘
         │
         └──────────────────▶ Reinicia do início (loop)
```

---

## Fórmulas Utilizadas

| Parâmetro | Fórmula | Descrição |
|---|---|---|
| Passos por dente | `a = ppv / Z` | Incremento angular de 1/Z de volta |
| Diâmetro externo | `De = M × (Z + 2)` | Fórmula padrão para engrenagens cilíndricas de dente reto |
| Profundidade de corte | `H = 2,166 × M` | Fórmula empírica (altura total do dente) |

> A constante **2,166** corresponde a `2 × addendum + dedendum` normalizado: `H ≈ (2,0 + 0,166) × M`, onde o addendum = M e o dedendum ≈ 1,166 × M (padrão ISO).

---

## Parâmetros Configuráveis

Os seguintes valores podem ser ajustados diretamente no código:

| Variável | Valor padrão | Descrição |
|---|---|---|
| `ppv` | `32000` | Passos por volta do eixo divisor. Calcule: `passos_motor × relação_redução × micro_stepping` |
| `interPasso` | `50` | Intervalo em µs entre cada semi-pulso STEP. Diminuir = motor mais rápido |
| `DEBOUNCE_MS` | `40` | Janela de debounce dos botões em ms |
| Z máximo | `100` | Limite máximo de dentes (ajuste em `selecionar_dentes()`) |

### Calculando `ppv`

```
ppv = passos_por_volta_do_motor × micro_stepping × relação_de_redução

Exemplo:
  Motor NEMA 17 = 200 passos/volta
  Driver em 1/16 de passo → micro_stepping = 16
  Redução mecânica 10:1
  ppv = 200 × 16 × 10 = 32.000 ✓
```

---

## Tabela de Módulos (ISO 54)

O vetor `tabM[16]` contém os 16 módulos normalizados suportados:

| Índice | M | Índice | M |
|---|---|---|---|
| 1 | 0,30 | 9  | 2,00 |
| 2 | 0,40 | 10 | 2,50 |
| 3 | 0,50 | 11 | 3,00 |
| 4 | 0,60 | 12 | 4,00 |
| 5 | 0,80 | 13 | 5,00 |
| 6 | 1,00 | 14 | 6,00 |
| 7 | 1,25 | 15 | 8,00 |
| 8 | 1,50 | 16 | 10,00 |

---

## Referência das Funções

| Função | Retorno | Descrição |
|---|---|---|
| `gira(direcao)` | void | Envia `a` pulsos STEP ao driver. `1` = CW, `0` = CCW |
| `setup()` | void | Inicializa serial, pinos, I²C e display OLED |
| `limpar_tela()` | void | Apaga todos os pixels do display |
| `botao_estavel(pino)` | bool | Retorna `true` se o botão permanecer HIGH por 40 ms |
| `ler_entrada()` | int | Bloqueia até detectar botão válido; retorna 0, 1 ou 2 |
| `selecionar_modulo()` | float | Interface de seleção de M; retorna valor de `tabM[]` |
| `selecionar_dentes()` | int | Interface de seleção de Z; retorna valor de 1 a 100 |
| `confirmar_parametros()` | int | Exibe resumo; retorna 1 (OK) ou 0 (cancelado) |
| `usinagem()` | void | Loop de controle dente a dente |
| `encerrar()` | void | Exibe mensagem final e aguarda 4 s |
| `loop()` | void | Orquestra todas as etapas em ciclo infinito |

---

## Solução de Problemas

| Sintoma | Causa provável | Solução |
|---|---|---|
| Display não liga | Endereço I²C errado ou cabeamento | Verificar pull-ups SDA/SCL e confirmar endereço com scanner I²C |
| Motor não gira | Pinos STEP/DIR invertidos ou driver sem tensão | Confirmar alimentação do driver e mapeamento de pinos |
| Motor treme mas não avança | `interPasso` muito baixo (velocidade alta demais) | Aumentar `interPasso` (ex.: 100–200 µs) |
| Botões registram múltiplos cliques | Bouncing elétrico | Aumentar `DEBOUNCE_MS` ou adicionar capacitor de 100 nF no botão |
| Divisão imprecisa | `ppv` incorreto | Recalcular `ppv` com `passos_motor × micro_stepping × redução` |
| "Falha ao iniciar SSD1306" no serial | Display não responde no I²C | Verificar alimentação (3,3 V), endereço (0x3C vs 0x3D) e cabos SDA/SCL |

---

## Licença

Projeto de uso educacional e pessoal. Adapte livremente para sua aplicação.
