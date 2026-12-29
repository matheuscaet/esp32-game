# Nave Estelar: video game no ESP32 com controle de PS4

Jogo de nave para a placa **ESP32-2432S028** ("Cheap Yellow Display", tela touch de 2.8", ST7789 ou ILI9341).
Você joga com um **controle de PS4 (DualShock 4) via Bluetooth**.

![Demonstração do jogo](docs/gameplay.gif)

<details>
<summary>Telas do jogo</summary>

![Telas: inicial, jogando, pausa e fim de jogo](docs/telas.png)

</details>

> As imagens vêm de uma simulação no computador que usa o mesmo desenho, as mesmas cores de 8 bits, a mesma fonte e a mesma lógica do código, com um jogador automático. Na placa real, as cores podem variar um pouco de acordo com a tela.

> Funciona porque o ESP32 clássico tem **Bluetooth Classic (BR/EDR)**, que é o que o controle de PS4 usa.
> O ESP32-S3, o C3 e o C6 **não** servem, porque têm só BLE.

## Controles

| Controle PS4 | Ação |
|---|---|
| Analógico esquerdo / D-pad | Mover a nave |
| ✕ (ou R1 / R2) | Atirar |
| OPTIONS | Pausar / continuar |

Na tela touch, toque e arraste para mover a nave. Ela atira sozinha enquanto você estiver tocando.

O controle vibra quando você leva dano ou destrói um inimigo grande, e a luz dele mostra as vidas (verde → amarelo → vermelho).
O LED da placa fica verde quando tem um controle conectado e pisca em azul enquanto espera um.

## Instalação (Arduino IDE)

1. **Instale o core ESP32 com Bluepad32**
   - Em *Arquivo → Preferências → URLs adicionais do Gerenciador de Placas*, adicione:
     ```
     https://raw.githubusercontent.com/ricardoquesada/esp32-arduino-lib-builder/master/bluepad32_files/package_esp32_bluepad32_index.json
     ```
   - Em *Ferramentas → Placa → Gerenciador de Placas*, procure **esp32_bluepad32** e instale.
2. **Instale a biblioteca LovyanGFX**
   - Em *Ferramentas → Gerenciar Bibliotecas*, procure **LovyanGFX** (de lovyan03) e instale.
3. **Escolha a placa** em *Ferramentas → Placa → esp32_bluepad32 → ESP32 Dev Module*.
4. Abra `NaveEstelar/NaveEstelar.ino`, selecione a porta USB e clique em **Carregar**.

> **Chip da tela:** o código vem configurado para o **ST7789**, o chip da placa testada. Algumas placas vêm com **ILI9341**, mesmo quando o anúncio diz outra coisa. Se a imagem sair embaralhada ou a tela ficar sem imagem, mude `DISPLAY_ST7789` para `0` em `NaveEstelar/display_config.h` e grave de novo.

> Se o upload não começar, segure o botão **BOOT** da placa enquanto aparece "Connecting...".

## Parear o controle de PS4

1. Ligue a placa.
2. No controle, segure **SHARE + PS** até a luz piscar rápido (em branco).
3. Em alguns segundos ele conecta. O controle vibra, a luz fica azul e a tela mostra "Controle: DualShock 4".

Depois do primeiro pareamento, basta apertar **PS** para reconectar.

Para **esquecer os controles pareados**, segure o botão **BOOT** da placa enquanto liga ou reseta.

> Se o controle estiver pareado com um PS4 ligado por perto, ele pode se conectar ao console em vez da placa.

## Problemas comuns

| Sintoma | Solução |
|---|---|
| Cores invertidas (fundo branco) | Em `display_config.h`, mude `DISPLAY_INVERTER_CORES` para `true` |
| Vermelho e azul trocados | Mude `DISPLAY_ORDEM_BGR` para `true` |
| Tela embaralhada, branca ou sem imagem | A placa pode ter outro chip de tela: em `display_config.h`, troque `DISPLAY_ST7789` de `1` para `0` (ILI9341), ou o contrário |
| Touch com posição errada | Ajuste `x_min/x_max/y_min/y_max` ou `offset_rotation` do touch em `display_config.h` |
| Controle não conecta | Confira o Monitor Serial (115200). Segure BOOT ao ligar para limpar pareamentos e pareie de novo |

## Estrutura

```
NaveEstelar/
  NaveEstelar.ino     # jogo: entrada, lógica, desenho
  display_config.h    # pinos e configuração do display/touch da CYD
```

Detalhes técnicos:
- O jogo desenha num sprite de 8 bits (RGB332) e envia para a tela de uma vez, sem tremer a imagem.
  Se faltar RAM, ele desenha em faixas menores automaticamente.
- O sprite é alocado **antes** de ligar o Bluetooth, para garantir memória.
- O código foi compilado com o core `esp32_bluepad32` 4.1.0 + LovyanGFX: usa 62% da flash e 28% da RAM.

## Ideias para continuar

- Som pelo alto-falante da placa (GPIO 26)
- Power-ups (tiro triplo, escudo)
- Chefe a cada 5 níveis
- Modo 2 jogadores (o Bluepad32 aceita vários controles)
- Recordes no cartão microSD
