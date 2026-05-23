// =============================================================================
// DIVISOR DE ENGRENAGEM — ESP32 + Display OLED SSD1306 + Driver de Passo
// =============================================================================
// Projeto: Divisor automático para fresamento de engrenagens
// Hardware: ESP32, display OLED 128×64 (I²C), driver de motor de passo
//
// Fluxo principal:
//   1. Usuário escolhe o Módulo (M) da engrenagem
//   2. Usuário escolhe o número de Dentes (Z)
//   3. O sistema calcula: passos/dente (a), diâmetro externo (De), profundidade (H)
//   4. Confirmação dos parâmetros
//   5. Processo de usinagem dente a dente (motor avança/recua via botões)
//   6. Mensagem de encerramento e reinício
// =============================================================================

// ─────────────────────────────────────────────────────────────────────────────
// BIBLIOTECAS
// Wire.h          → protocolo I²C (comunicação com o display)
// Adafruit_GFX.h  → primitivas gráficas genéricas (texto, linhas, formas)
// Adafruit_SSD1306→ driver específico do controlador do display OLED
// ─────────────────────────────────────────────────────────────────────────────
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>

// ─────────────────────────────────────────────────────────────────────────────
// CONFIGURAÇÃO DO DISPLAY
// SCREEN_WIDTH / SCREEN_HEIGHT → resolução em pixels do painel OLED (128×64)
// OLED_RESET = -1              → sem pino de reset dedicado; usa reset por software
// display                      → objeto global que representa o display
// ─────────────────────────────────────────────────────────────────────────────
#define SCREEN_WIDTH 128
#define SCREEN_HEIGHT 64
#define OLED_RESET   -1
Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, OLED_RESET);

// ─────────────────────────────────────────────────────────────────────────────
// MAPEAMENTO DE PINOS
// ─────────────────────────────────────────────────────────────────────────────
#define dirPin  4    // DIR  do driver — define SENTIDO de rotação (HIGH=↑ / LOW=↓)
#define stepPin 3    // STEP do driver — cada pulso HIGH→LOW avança 1 micro-passo
#define btEsq   10   // Botão ESQUERDO  → diminui valor / cancela / retrocede
#define btMed   21   // Botão DO MEIO   → confirma seleção / inicia processo
#define btDir   20   // Botão DIREITO   → aumenta valor / avança próximo dente
#define sda     8    // Linha de dados  I²C do display OLED
#define scl     9    // Linha de clock  I²C do display OLED

// ─────────────────────────────────────────────────────────────────────────────
// VARIÁVEIS GLOBAIS
// ─────────────────────────────────────────────────────────────────────────────
int   interPasso  = 50;     // Intervalo em µs entre cada semi-pulso STEP
                            //   (controla velocidade: menor = mais rápido)
int   tempo       = 100;    // Reservado para uso futuro (ex.: delay entre dentes)
int   a           = 0;      // Número de passos para girar exatamente 1/Z de volta
int   Z           = 0;      // Número de dentes da engrenagem a fresar
int   i           = 0;      // Contador interno do laço de passos em gira()
int   cont        = 0;      // Contador de dentes já usinados
int   escolha1    = 1;      // Reservado (seleção de menu legado)
int   escolha2    = 1;      // Reservado (seleção de menu legado)
int   estadoDir   = 1;      // Estado anterior do botão DIR (para debounce manual)
int   estadoEsq   = 1;      // Estado anterior do botão ESQ (para debounce manual)
int   estadoMed   = 1;      // Estado anterior do botão MED (para debounce manual)
float ppv         = 32000;  // Passos Por Volta completa do eixo divisor
                            //   (depende do motor + micro-stepping do driver)
float De          = 0;      // Diâmetro Externo calculado da engrenagem [mm]
float H           = 0;      // Profundidade de corte por dente [mm]
float M           = 0;      // Módulo selecionado pelo usuário (grandeza ISO 54)
int   idxM        = 0;      // Índice corrente dentro do vetor tabM[]
int   ultimoBotao = -1;     // Último botão detectado (reservado para uso futuro)

// ─────────────────────────────────────────────────────────────────────────────
// TABELA DE MÓDULOS NORMALIZADOS (ISO 54)
// Módulo define o tamanho relativo dos dentes; valores padronizados pela norma.
// O array possui 16 posições (índices 0..15).
// ─────────────────────────────────────────────────────────────────────────────
float tabM[16] = {0.3, 0.4, 0.5, 0.6, 0.8, 1.0,
                  1.25, 1.5, 2.0, 2.5, 3.0, 4.0,
                  5.0, 6.0, 8.0, 10.0};


// =============================================================================
// FUNÇÃO: gira(direcao)
// Objetivo: enviar a sequência de pulsos STEP ao driver para girar o motor
//           exatamente 'a' passos no sentido indicado por 'direcao'.
//
// Parâmetro:
//   direcao = 1 → sentido horário  (DIR = HIGH)
//   direcao = 0 → sentido anti-horário (DIR = LOW)
//
// Funcionamento:
//   Cada iteração do laço gera um ciclo LOW→HIGH no pino STEP.
//   O intervalo 'interPasso' (µs) entre as transições define a velocidade.
//   Total de pulsos = a = ppv / Z  → equivale a exatamente 1/Z de volta.
//
// ⚠️  NÃO MODIFICAR — altera diretamente o posicionamento mecânico.
// =============================================================================
void gira(int direcao)
{
  Serial.println(direcao);        // Debug: imprime sentido antes de girar
  digitalWrite(stepPin, LOW);     // Garante estado inicial LOW no pino STEP

  if (direcao == 1)               // ── Sentido horário ──
  {
    digitalWrite(dirPin, HIGH);   // Informa ao driver o sentido CW
    for (i = 0; i <= a; i++)      // Repete 'a+1' vezes (i vai de 0 até a, inclusive)
    {
      digitalWrite(stepPin, LOW);
      delayMicroseconds(interPasso); // Meio período LOW
      digitalWrite(stepPin, HIGH);
      delayMicroseconds(interPasso); // Meio período HIGH → borda de subida = 1 passo
    }
  }

  if (direcao == 0)               // ── Sentido anti-horário ──
  {
    digitalWrite(dirPin, LOW);    // Informa ao driver o sentido CCW
    for (i = 0; i <= a; i++)      // Mesma lógica, pinos invertidos para clareza
    {
      digitalWrite(stepPin, HIGH);
      delayMicroseconds(interPasso);
      digitalWrite(stepPin, LOW);
      delayMicroseconds(interPasso);
    }
  }

  Serial.println(direcao);        // Debug: confirma término da rotação
}


// =============================================================================
// FUNÇÃO: setup()
// Objetivo: inicializar todos os periféricos uma única vez ao ligar o sistema.
//
// Etapas:
//   1. Abre porta serial (debug via monitor serial a 9600 baud)
//   2. Configura pinos de saída (STEP, DIR) e entrada (3 botões)
//   3. Inicia barramento I²C nos pinos personalizados (sda=8, scl=9)
//   4. Inicializa o display OLED no endereço padrão 0x3C
//   5. Prepara o display (cor branca, limpa e envia frame vazio)
//
// =============================================================================
void setup()
{
  Serial.begin(9600);              // Inicia serial para mensagens de debug

  // Pinos de controle do driver de passo
  pinMode(stepPin, OUTPUT);
  pinMode(dirPin,  OUTPUT);

  // Pinos dos botões como entrada digital pura (sem pull-up interno)
  // O hardware externo deve prover o pull-down ou pull-up conforme o circuito
  pinMode(btEsq,   INPUT);
  pinMode(btMed,   INPUT);
  pinMode(btDir,   INPUT);

  // Inicializa I²C nos pinos customizados do ESP32
  Wire.begin(sda, scl);

  // Tenta iniciar o display; trava o programa se não responder
  if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C))
  {
    Serial.println(F("Falha ao iniciar SSD1306"));
    while (true); // Loop infinito — exige intervenção manual
  }

  // Configura cor padrão do texto e limpa o buffer do display
  display.setTextColor(SSD1306_WHITE);
  display.clearDisplay();
  display.display();              // Envia buffer vazio → apaga tela física
}


// =============================================================================
// FUNÇÃO: limpar_tela()
// Objetivo: apagar todo o conteúdo visível no display OLED.
//
// Funcionamento:
//   clearDisplay() zera o buffer interno de pixels.
//   display()      transfere o buffer (zerado) ao controlador SSD1306,
//                  tornando a tela fisicamente preta.
// Uso: sempre chamada antes de desenhar uma nova tela completa.
// =============================================================================
void limpar_tela()
{
  display.clearDisplay();
  display.display();
}


// =============================================================================
// FUNÇÃO: botao_estavel(pino) → bool
// Objetivo: confirmar se um botão realmente foi pressionado (anti-ruído/debounce).
//
// Problema resolvido:
//   Botões mecânicos geram múltiplos pulsos rápidos (bouncing) ao serem
//   pressionados. Sem debounce, uma única pressão pode ser lida como várias.
//
// Estratégia — "confirmação por janela de tempo":
//   Monitora o pino por DEBOUNCE_MS milissegundos consecutivos.
//   Se o pino cair para LOW em qualquer momento nesse intervalo,
//   é ruído → retorna false (pressão inválida).
//   Se permanecer HIGH durante todo o intervalo → retorna true (pressão real).
//
// Parâmetro: pino → número do GPIO a monitorar
// Retorno:   true  = pressão estável confirmada
//            false = spike/ruído elétrico, ignorar
// =============================================================================
#define DEBOUNCE_MS 40   // Janela de estabilidade em milissegundos

bool botao_estavel(int pino)
{
  unsigned long inicio = millis();          // Marca o instante inicial
  while (millis() - inicio < DEBOUNCE_MS)  // Aguarda DEBOUNCE_MS ms
  {
    if (digitalRead(pino) == LOW) return false; // Caiu antes: é ruído
    delay(5);                                   // Pequena pausa entre leituras
  }
  return true;  // Ficou HIGH durante toda a janela → pressão real
}


// =============================================================================
// FUNÇÃO: ler_entrada() → int
// Objetivo: aguardar e identificar qual dos três botões foi pressionado.
//
// Funcionamento:
//   Detecta a transição LOW→HIGH (borda de subida) em cada botão.
//   Ao detectar a borda, chama botao_estavel() para confirmar a pressão.
//   Bloqueia (loop infinito) até que um botão válido seja detectado.
//
// Retorno:
//   0 → btEsq pressionado  (diminuir / cancelar / voltar)
//   1 → btDir pressionado  (aumentar / avançar / confirmar ação)
//   2 → btMed pressionado  (confirmar seleção / OK)
//
// Nota: o delay(30) inicial descarta qualquer ruído residual do evento anterior.
// =============================================================================
int ler_entrada()
{
  // Lê o estado atual como referência (estado "anterior") após pequena pausa
  int prevEsq = digitalRead(btEsq);
  int prevDir = digitalRead(btDir);
  int prevMed = digitalRead(btMed);
  delay(30);                              // Descarta ruído residual

  while (true)                            // Espera ativa até um botão válido
  {
    int curEsq = digitalRead(btEsq);
    int curDir = digitalRead(btDir);
    int curMed = digitalRead(btMed);

    // Verifica borda LOW→HIGH e confirma estabilidade antes de retornar
    if (curEsq == HIGH && prevEsq == LOW && botao_estavel(btEsq)) return 0;
    if (curDir == HIGH && prevDir == LOW && botao_estavel(btDir)) return 1;
    if (curMed == HIGH && prevMed == LOW && botao_estavel(btMed)) return 2;

    // Atualiza referência para próxima iteração
    prevEsq = curEsq;
    prevDir = curDir;
    prevMed = curMed;
  }
}


// =============================================================================
// FUNÇÃO AUXILIAR: _exibir_modulo()
// Objetivo: redesenhar a tela de seleção de módulo com o valor atual de tabM[idxM].
//
// Layout do display (128×64 px):
//   Linha 0  : título "-- Modulo (M) --"           [textSize=1, y=0]
//   Linha 1  : legenda dos botões                   [textSize=1, y=8]
//   Linha 18 : separador horizontal (linha branca)
//   Centro   : valor atual "M=X.XX" em fonte grande [textSize=2, y=30]
//   Linha 56 : índice atual "idx N/16"              [textSize=1, y=56]
//
// Chamada toda vez que o índice muda, garantindo atualização visual imediata.
// =============================================================================
void _exibir_modulo()
{
  display.clearDisplay();

  // ── Cabeçalho ──
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("-- Modulo (M) --"));
  display.println(F("Esq:-  Dir:+  Med:OK"));

  // ── Separador visual ──
  display.drawFastHLine(0, 18, SCREEN_WIDTH, SSD1306_WHITE);

  // ── Valor do módulo em destaque ──
  display.setTextSize(2);
  display.setCursor(28, 30);
  display.print(F("M="));
  display.println(tabM[idxM], 2);   // 2 casas decimais

  // ── Rodapé: posição no vetor ──
  display.setTextSize(1);
  display.setCursor(0, 56);
  display.print(F("idx "));
  display.print(idxM + 1);          // Exibe 1..16 em vez de 0..15
  display.print(F("/16"));

  display.display();                 // Envia buffer atualizado ao painel
}


// =============================================================================
// FUNÇÃO: selecionar_modulo() → float
// Objetivo: permitir ao usuário navegar pelo vetor tabM[] e confirmar um módulo.
//
// Interação:
//   btEsq → decrementa idxM (não desce abaixo de 0)
//   btDir → incrementa idxM (não sobe acima de 15)
//   btMed → retorna tabM[idxM] encerrando a seleção
//
// Retorno: valor float do módulo selecionado (ex.: 1.0, 2.5, 4.0)
// =============================================================================
float selecionar_modulo()
{
  _exibir_modulo();   // Exibe o estado inicial antes de aguardar entrada

  while (true)
  {
    switch (ler_entrada())
    {
      case 0:                         // btEsq → módulo menor
        if (idxM > 0) idxM--;
        _exibir_modulo();
        break;

      case 1:                         // btDir → módulo maior
        if (idxM < 15) idxM++;
        _exibir_modulo();
        break;

      case 2:                         // btMed → confirma e retorna
        return tabM[idxM];
    }
  }
}


// =============================================================================
// FUNÇÃO AUXILIAR: _exibir_dentes()
// Objetivo: redesenhar a tela de seleção do número de dentes com o valor atual de Z.
//
// Layout do display:
//   Linha 0  : título "N. de Dentes (Z)"            [textSize=1]
//   Linha 1  : legenda dos botões
//   Linha 18 : separador horizontal
//   Centro   : valor atual "Z=NN" em fonte grande   [textSize=2, y=30]
//
// Chamada após cada alteração de Z para manter o display sincronizado.
// =============================================================================
void _exibir_dentes()
{
  display.clearDisplay();

  // ── Cabeçalho ──
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("N. de Dentes (Z)"));
  display.println(F("Esq:-  Dir:+  Med:OK"));

  // ── Separador visual ──
  display.drawFastHLine(0, 18, SCREEN_WIDTH, SSD1306_WHITE);

  // ── Valor de Z em destaque ──
  display.setTextSize(2);
  display.setCursor(28, 30);
  display.print(F("Z="));
  display.println(Z);

  display.display();
}


// =============================================================================
// FUNÇÃO: selecionar_dentes() → int
// Objetivo: permitir ao usuário definir o número de dentes Z da engrenagem.
//
// Interação:
//   btEsq → decrementa Z (mínimo = 1, pois engrenagem com 0 dentes é inválida)
//   btDir → incrementa Z (máximo = 100)
//   btMed → retorna Z confirmado
//
// Retorno: número inteiro de dentes escolhido pelo usuário
// =============================================================================
int selecionar_dentes()
{
  _exibir_dentes();   // Exibe estado inicial

  while (true)
  {
    switch (ler_entrada())
    {
      case 0:                     // btEsq → menos dentes
        if (Z > 1) Z--;
        _exibir_dentes();
        break;

      case 1:                     // btDir → mais dentes
        if (Z < 100) Z++;
        _exibir_dentes();
        break;

      case 2:                     // btMed → confirma
        return Z;
    }
  }
}


// =============================================================================
// FUNÇÃO: confirmar_parametros() → int
// Objetivo: exibir o resumo completo dos parâmetros calculados e aguardar
//           a decisão do usuário (iniciar ou reiniciar seleção).
//
// Parâmetros exibidos:
//   M  → módulo escolhido
//   Z  → número de dentes
//   De → diâmetro externo da engrenagem  [De = M × (Z + 2)]
//   H  → profundidade de corte           [H  = 2,166 × M]
//   a  → passos por divisão              [a  = ppv / Z]
//
// Retorno:
//   1 → usuário pressionou btMed → prosseguir para usinagem
//   0 → qualquer outro botão    → reiniciar a seleção de parâmetros
// =============================================================================
int confirmar_parametros()
{
  display.clearDisplay();

  // ── Cabeçalho ──
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("--- Parametros ---"));

  // ── Resumo dos parâmetros calculados ──
  display.print(F("M="));  display.print(M, 2);
  display.print(F("  Z=")); display.println(Z);
  display.print(F("De=")); display.print(De, 2); display.println(F("mm"));
  display.print(F("H="));  display.print(H, 3);  display.println(F("mm"));
  display.print(F("a="));  display.print(a);      display.println(F(" passos"));

  // ── Separador e instrução ──
  display.drawFastHLine(0, 46, SCREEN_WIDTH, SSD1306_WHITE);
  display.setCursor(0, 50);
  display.println(F("Med:INICIAR  Esq/Dir:NAO"));
  display.display();

  // ── Decisão do usuário ──
  if (ler_entrada() != 2)   // Qualquer botão diferente de Med = cancelar
  {
    limpar_tela();
    return 0;               // Sinaliza: reiniciar seleção
  }
  return 1;                 // Sinaliza: prosseguir para usinagem
}


// =============================================================================
// FUNÇÃO: usinagem()
// Objetivo: conduzir o processo de divisão dente a dente, controlando o motor
//           e exibindo o progresso no display.
//
// Funcionamento:
//   - O display mostra "dente_atual / total" como progresso
//   - O usuário avança (btDir) ou recua (btEsq) manualmente entre os dentes
//   - Ao pressionar btDir: o motor gira 'a' passos (1/Z de volta) no sentido CW
//     e o contador é incrementado
//   - Ao pressionar btEsq: o motor gira 'a' passos no sentido CCW (desfaz)
//     e o contador é decrementado (mínimo = 0)
//   - btMed é ignorado durante a usinagem (evita avanços acidentais)
//   - O loop encerra quando cont == Z (todos os dentes foram fresados)
//
// ⚠️  O avanço no último dente NÃO gira o motor (evita ultrapassar a 1ª ranhura).
// =============================================================================
void usinagem()
{
  int cont = 0;   // Contador local: dentes já usinados neste ciclo

  // ── Tela inicial de usinagem ──
  display.clearDisplay();
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println(F("--- Usinagem ---"));
  display.drawFastHLine(0, 10, SCREEN_WIDTH, SSD1306_WHITE);

  // Exibe progresso inicial: "1/Z"
  display.setTextSize(2);
  display.setCursor(0, 16);
  display.print(cont + 1);   // +1: exibe posição corrente (1-based)
  display.print(F("/"));
  display.println(Z);

  display.setTextSize(1);
  display.setCursor(0, 40);
  display.print(F("Esq:Volta  Dir:Avanca"));
  display.display();

  // ── Loop principal de divisão ──
  while (cont < Z)
  {
    int entrada = ler_entrada();   // Aguarda ação do usuário

    switch (entrada)
    {
      case 1:                      // btDir → Avançar para o próximo dente
        // Só gira se ainda não chegou ao último dente
        // (no último, o operador usa a fresa e confirma manualmente)
        if (cont < Z - 1)
        {
          gira(1);                 // Gira CW 'a' passos (1 divisão)
        }
        cont++;                    // Registra que este dente foi processado
        break;

      case 0:                      // btEsq → Recuar um dente (correção)
        if (cont > 0)
        {
          gira(0);                 // Gira CCW 'a' passos (desfaz 1 divisão)
          cont--;
        }
        break;

      case 2:                      // btMed → ignorado durante usinagem
        break;
    }

    // ── Atualiza display após cada ação ──
    display.clearDisplay();
    display.setTextSize(1);
    display.setCursor(0, 0);
    display.println(F("--- Usinagem ---"));
    display.drawFastHLine(0, 10, SCREEN_WIDTH, SSD1306_WHITE);

    display.setTextSize(2);
    display.setCursor(0, 16);
    display.print(cont + 1);
    display.print(F("/"));
    display.println(Z);

    display.setTextSize(1);
    display.setCursor(0, 40);
    display.print(F("Esq:Volta  Dir:Avanca"));
    display.display();

    // ── Debug serial: botão pressionado e posição atual ──
    Serial.print("Botao:");
    Serial.println(entrada);
    Serial.print("Contador:");
    Serial.println(cont);
  }
  // cont == Z → todos os dentes concluídos → função retorna
}


// =============================================================================
// FUNÇÃO: encerrar()
// Objetivo: exibir mensagem de conclusão e aguardar antes de reiniciar o ciclo.
//
// Funcionamento:
//   Mostra "Processo Encerrado!" com o total de dentes usinados por 4 segundos,
//   depois limpa a tela e retorna ao loop() para nova seleção de parâmetros.
// =============================================================================
void encerrar()
{
  display.clearDisplay();

  // ── Mensagem de conclusão em fonte grande ──
  display.setTextSize(2);
  display.setCursor(4, 10);
  display.println(F("Processo"));
  display.setCursor(4, 35);
  display.println(F("Encerrado!"));

  // ── Rodapé: quantos dentes foram feitos ──
  display.setTextSize(1);
  display.setCursor(20, 56);
  display.print(Z);
  display.print(F(" dentes OK"));
  display.display();

  delay(4000);    // Mantém mensagem visível por 4 segundos
  limpar_tela();  // Apaga tela → pronto para próximo ciclo
}


// =============================================================================
// FUNÇÃO: loop()
// Objetivo: ciclo principal infinito — orquestra todas as etapas do sistema.
//
// Sequência:
//   1. selecionar_modulo()      → usuário escolhe M (navegação no vetor tabM)
//   2. selecionar_dentes()      → usuário escolhe Z (1 a 100)
//   3. Cálculo dos parâmetros:
//        a  = ppv / Z           → passos necessários para girar 1/Z de volta
//        De = M × (Z + 2)       → diâmetro externo (fórmula padrão de engrenagens)
//        H  = 2,166 × M         → profundidade de corte (fórmula empírica)
//   4. confirmar_parametros()   → exibe resumo; btMed=prossegue, outro=reinicia
//   5. usinagem()               → processo dente a dente com controle do motor
//   6. encerrar()               → mensagem final; retorna ao início automaticamente
// =============================================================================
void loop()
{
  // ── Etapa 1: Seleção do módulo da engrenagem ────────────────────────────
  M = selecionar_modulo();

  // ── Etapa 2: Seleção do número de dentes ────────────────────────────────
  Z = selecionar_dentes();

  // ── Etapa 3: Cálculo dos parâmetros da engrenagem ───────────────────────
  a  = (int)(ppv / Z);   // Passos por dente (truncado para int)
  De = M * (Z + 2);       // Diâmetro externo [mm]  — fórmula: De = M(Z+2)
  H  = 2.166 * M;         // Profundidade de corte [mm] — fórmula empírica

  // ── Etapa 4: Confirmação dos parâmetros ─────────────────────────────────
  // Se o usuário cancelar, loop() retorna e recomeça do início (etapa 1)
  if (!confirmar_parametros())
  {
    return;
  }

  // ── Etapa 5: Processo de usinagem dente a dente ─────────────────────────
  usinagem();

  // ── Etapa 6: Encerramento e reinício automático ──────────────────────────
  encerrar();
}