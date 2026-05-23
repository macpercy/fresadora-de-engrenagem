================================================================================
  DIVISOR DE ENGRENAGEM — ESP32-C3 Mini
================================================================================

Controlador automatico de divisao angular para fresamento de engrenagens.
Hardware: ESP32-C3 Mini + acoplador, display OLED SSD1306 128x64, driver de
motor de passo (A4988 ou DRV8825).


--------------------------------------------------------------------------------
  SUMARIO
--------------------------------------------------------------------------------

  1. Visao Geral
  2. Hardware Necessario
  3. Ligacoes (Pinout)
  4. Dependencias de Software
  5. Como Funciona
  6. Fluxo de Operacao
  7. Formulas Utilizadas
  8. Parametros Configuráveis
  9. Tabela de Modulos ISO 54
 10. Referencia das Funcoes
 11. Solucao de Problemas


--------------------------------------------------------------------------------
  1. VISAO GERAL
--------------------------------------------------------------------------------

O Divisor de Engrenagem automatiza a etapa de indexacao angular em tornos e
fresadoras. O operador informa o modulo (M) e o numero de dentes (Z) da
engrenagem desejada. O sistema calcula quantos passos o motor deve girar entre
cada dente e controla o eixo divisor com precisao. O progresso e exibido em
tempo real no display OLED.

Fluxo resumido:
  [Liga] -> Escolhe M -> Escolhe Z -> Confirma -> Usina dente a dente -> [Fim]


--------------------------------------------------------------------------------
  2. HARDWARE NECESSARIO
--------------------------------------------------------------------------------

  Componente           Especificacao
  -------------------  ---------------------------------------------------------
  Microcontrolador     ESP32-C3 Mini com acoplador de expansao de pinos
  Display              OLED SSD1306, 128x64 px, interface I2C, endereco 0x3C
  Driver de passo      A4988 ou DRV8825 (interface STEP/DIR)
  Motor de passo       NEMA 17 ou similar; ajuste ppv conforme micro-stepping
  Botoes               3x botao tatil normalmente aberto (NA)
  Fonte                3,3 V para ESP32-C3; tensao adequada ao motor/driver


--------------------------------------------------------------------------------
  3. LIGACOES (PINOUT)
--------------------------------------------------------------------------------

  Sinal          GPIO (ESP32-C3)   Destino / Observacao
  -------------  ----------------  --------------------------------------------
  STEP           GPIO 3            Pino STEP do driver de passo
  DIR            GPIO 4            Pino DIR do driver de passo
  SDA (I2C)      GPIO 1  (*)       Pino SDA do display OLED
  SCL (I2C)      GPIO 0  (*)       Pino SCL do display OLED
  Botao Esq      GPIO 10           Pull-down externo de 10 kOhm para GND
  Botao Meio     GPIO 21           Pull-down externo de 10 kOhm para GND
  Botao Dir      GPIO 20           Pull-down externo de 10 kOhm para GND

  (*) ATENCAO — GPIO 8 e GPIO 9 sao pinos de strapping no ESP32-C3:
      - GPIO 9 e o pino de selecao de modo de boot. Se estiver em LOW durante
        o reset, o chip entra em modo de gravacao e nao executa o firmware.
        NAO use GPIO 9 como SCL.
      - GPIO 8 tem pull-up interno que pode interferir com o barramento I2C.
      Use GPIO 0 (SCL) e GPIO 1 (SDA) para o display. Esses pinos sao de
      uso geral no C3 e nao possuem restricoes de boot.

  Os botoes usam INPUT puro (sem pull-up interno). O circuito externo deve
  ter resistor de 10 kOhm entre o pino e GND. Ao pressionar, o pino vai
  para HIGH (3,3 V).


--------------------------------------------------------------------------------
  4. DEPENDENCIAS DE SOFTWARE
--------------------------------------------------------------------------------

  Instale pela Arduino IDE em: Ferramentas > Gerenciar Bibliotecas

  Biblioteca              Versao minima   Autor
  ----------------------  --------------  --------
  Adafruit SSD1306        2.5             Adafruit
  Adafruit GFX Library    1.11            Adafruit
  Wire                    nativa          Arduino / Espressif

  Placa: "ESP32C3 Dev Module" em Ferramentas > Placa.
  (Instale o pacote "esp32 by Espressif" pelo Boards Manager se necessario.)


--------------------------------------------------------------------------------
  5. COMO FUNCIONA
--------------------------------------------------------------------------------

  MOTOR DE PASSO E DIVISAO ANGULAR
  ---------------------------------
  Um motor de passo avanca em incrementos fixos chamados passos. A variavel
  "ppv" (passos por volta) representa quantos pulsos sao necessarios para o
  eixo divisor completar 360 graus.

  Para fresar Z dentes igualmente espacados, divide-se a volta em Z partes:

      passos por dente (a) = ppv / Z

  A funcao gira() envia exatamente "a" pulsos ao driver a cada chamada,
  garantindo que o eixo avance precisamente 360/Z graus entre os dentes.

  INTERFACE DE USUARIO
  --------------------
  Tres botoes controlam toda a navegacao:

  Botao       Simbolo   Em selecao             Em usinagem
  ----------  --------  ---------------------  ------------------
  Esquerdo    - / Voltar  Diminui valor          Recua 1 dente
  Meio        OK          Confirma selecao       Ignorado
  Direito     + / Avanca  Aumenta valor          Avanca 1 dente

  DEBOUNCE POR SOFTWARE
  ----------------------
  Botoes mecanicos geram multiplos pulsos ao serem pressionados (bouncing).
  A funcao botao_estavel() resolve isso monitorando o pino por 40 ms: so
  considera a pressao valida se o pino permanecer em HIGH durante todo esse
  intervalo.


--------------------------------------------------------------------------------
  6. FLUXO DE OPERACAO
--------------------------------------------------------------------------------

  LIGA O SISTEMA
       |
       v
  [Selecionar Modulo]
    btEsq / btDir navegam pelo vetor tabM[] (16 valores ISO 54)
    btMed confirma
       |
       v
  [Selecionar Dentes]
    btEsq / btDir ajustam Z de 1 a 100
    btMed confirma
       |
       v
  [Calcular Parametros]
    a  = ppv / Z       (passos por dente)
    De = M x (Z + 2)   (diametro externo em mm)
    H  = 2,166 x M     (profundidade de corte em mm)
       |
       v
  [Confirmar Parametros] ---- btEsq ou btDir ----> Reinicia do inicio
    btMed = prosseguir
       |
       v
  [Usinagem Dente a Dente]
    btDir -> gira sentido horario + cont++
    btEsq -> gira sentido anti-horario + cont--
    Display exibe: "dente_atual / Z"
    Loop encerra quando cont == Z
       |
       v
  [Processo Encerrado]
    Exibe mensagem por 4 segundos
       |
       v
  Reinicia do inicio (loop infinito)


--------------------------------------------------------------------------------
  7. FORMULAS UTILIZADAS
--------------------------------------------------------------------------------

  Parametro            Formula             Descricao
  -------------------  ------------------  ------------------------------------
  Passos por dente     a = ppv / Z         Incremento de 1/Z de volta
  Diametro externo     De = M x (Z + 2)    Formula padrao para engrenagens de
                                           dente reto (mm)
  Profundidade corte   H = 2,166 x M       Altura total do dente (mm)

  A constante 2,166 corresponde a:
    addendum  = 1,000 x M  (cabeca do dente)
    dedendum  = 1,166 x M  (pe do dente, padrao ISO)
    H = addendum + dedendum = 2,166 x M


--------------------------------------------------------------------------------
  8. PARAMETROS CONFIGURÁVEIS
--------------------------------------------------------------------------------

  Variavel      Valor padrao  Descricao
  ------------  ------------  -------------------------------------------------
  ppv           32000         Passos por volta completa do eixo divisor.
                              Calcule: passos_motor x micro_stepping x reducao
  interPasso    50            Intervalo em microssegundos entre cada semi-pulso
                              STEP. Diminuir = mais rapido; aumentar = mais lento
  DEBOUNCE_MS   40            Janela de debounce dos botoes em milissegundos
  Z maximo      100           Limite de dentes (altere em selecionar_dentes())

  COMO CALCULAR ppv:

    ppv = passos_por_volta_do_motor x micro_stepping x reducao_mecanica

    Exemplo:
      Motor NEMA 17   = 200 passos/volta
      Driver em 1/16  -> micro_stepping = 16
      Reducao 10:1    -> reducao = 10
      ppv = 200 x 16 x 10 = 32.000


--------------------------------------------------------------------------------
  9. TABELA DE MODULOS ISO 54
--------------------------------------------------------------------------------

  O vetor tabM[16] contem os modulos normalizados disponiveis para selecao:

  Indice   M       Indice   M
  -------  ------  -------  ------
    1      0,30      9      2,00
    2      0,40     10      2,50
    3      0,50     11      3,00
    4      0,60     12      4,00
    5      0,80     13      5,00
    6      1,00     14      6,00
    7      1,25     15      8,00
    8      1,50     16      10,00


--------------------------------------------------------------------------------
 10. REFERENCIA DAS FUNCOES
--------------------------------------------------------------------------------

  Funcao                  Retorno  Descricao
  ----------------------  -------  --------------------------------------------
  gira(direcao)           void     Envia "a" pulsos STEP. 1 = horario, 0 = CCW
  setup()                 void     Inicializa serial, pinos, I2C e display OLED
  limpar_tela()           void     Apaga todos os pixels do display
  botao_estavel(pino)     bool     true se botao ficar HIGH por DEBOUNCE_MS ms
  ler_entrada()           int      Aguarda botao valido; retorna 0, 1 ou 2
  selecionar_modulo()     float    Selecao de M; retorna valor de tabM[]
  selecionar_dentes()     int      Selecao de Z; retorna valor de 1 a 100
  confirmar_parametros()  int      Exibe resumo; retorna 1 (OK) ou 0 (cancelado)
  usinagem()              void     Loop de controle dente a dente
  encerrar()              void     Exibe mensagem final e aguarda 4 s
  loop()                  void     Orquestra todas as etapas em ciclo infinito


--------------------------------------------------------------------------------
 11. SOLUCAO DE PROBLEMAS
--------------------------------------------------------------------------------

  Sintoma                        Causa provavel              Solucao
  -----------------------------  --------------------------  -------------------
  Display nao liga               Pinos SDA/SCL errados ou    Usar GPIO 0 (SCL)
                                 GPIO 9 como SCL             e GPIO 1 (SDA)

  Chip nao boota / trava         GPIO 9 usado como SCL       Trocar SCL para
                                 puxado LOW no boot          GPIO 0

  Motor nao gira                 Pinos STEP/DIR invertidos   Confirmar fiacao
                                 ou driver sem tensao        e alimentacao

  Motor treme mas nao avanca     interPasso muito baixo      Aumentar interPasso
                                 (velocidade alta demais)    para 100-200 us

  Botoes registram multiplos     Bouncing eletrico           Aumentar DEBOUNCE_MS
  cliques por pressao                                        ou add capacitor
                                                             de 100 nF no botao

  Divisao imprecisa              ppv incorreto               Recalcular ppv com
                                                             motor x micro x red.

  "Falha ao iniciar SSD1306"     Display nao responde        Verificar 3,3 V,
  no monitor serial              no barramento I2C           endereco 0x3C/0x3D
                                                             e cabos SDA/SCL


================================================================================
  Projeto de uso educacional e pessoal. Adapte livremente para sua aplicacao.
================================================================================