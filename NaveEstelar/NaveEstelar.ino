// =====================================================================
//  NAVE ESTELAR - jogo de nave para ESP32-2432S028 (CYD 2.8")
//  Controle: DualShock 4 (PS4) via Bluetooth Classic, usando Bluepad32
//  Touch: funciona como alternativa (toque para mover e atirar)
//
//  Controles PS4:
//    Analógico esquerdo / D-pad ... mover
//    X (ou R1/R2) ................. atirar
//    OPTIONS ...................... pausar / começar
//
//  Parear o controle: segure SHARE + PS até a luz piscar rápido.
//  Esquecer controles pareados: segure o botão BOOT da placa ao ligar.
// =====================================================================

#include <Bluepad32.h>
#include <Preferences.h>
#include "display_config.h"

// ---------------------------------------------------------------------
// Tela e renderização
// ---------------------------------------------------------------------
constexpr int W = 320;
constexpr int H = 240;

static LGFX lcd;
static LGFX_Sprite canvas(&lcd);
static int bandH = H;  // altura da faixa renderizada de cada vez
static int oy = 0;     // deslocamento vertical da faixa atual

// Cores em RGB888 (uint32_t). O sprite de 8 bits converte sozinho.
constexpr uint32_t COR_FUNDO = 0x050512;
constexpr uint32_t COR_NAVE = 0x40C0FF;
constexpr uint32_t COR_CABINE = 0xFFFFFF;
constexpr uint32_t COR_FOGO1 = 0xFF8000;
constexpr uint32_t COR_FOGO2 = 0xFFFF00;
constexpr uint32_t COR_TIRO = 0x80FFFF;
constexpr uint32_t COR_TIRO_INIMIGO = 0xFF4060;
constexpr uint32_t COR_DRONE = 0xFF4080;
constexpr uint32_t COR_CACA = 0xFFA000;
constexpr uint32_t COR_TANQUE = 0x80FF40;
constexpr uint32_t COR_TEXTO = 0xFFFFFF;
constexpr uint32_t COR_DESTAQUE = 0xFFE040;
constexpr uint32_t COR_APAGADO = 0x707090;

// LED RGB da placa (ativo em nível baixo)
constexpr int LED_R = 4, LED_G = 16, LED_B = 17;
constexpr int PINO_BOOT = 0;

// ---------------------------------------------------------------------
// Entrada (controle + touch)
// ---------------------------------------------------------------------
ControllerPtr controles[BP32_MAX_GAMEPADS];

enum { BTN_TIRO = 1, BTN_START = 2 };
struct Entrada {
  float x = 0, y = 0;        // direção -1..1
  uint8_t btn = 0, ant = 0;  // botões agora / no quadro anterior
  bool toque = false;        // tela sendo tocada
  int tx = 0, ty = 0;        // posição do toque
  bool apertou(uint8_t b) const { return (btn & b) && !(ant & b); }
} in;

ControllerPtr controleAtivo() {
  for (auto c : controles)
    if (c && c->isConnected() && c->isGamepad()) return c;
  return nullptr;
}

void aoConectar(ControllerPtr ctl) {
  for (auto& c : controles) {
    if (c == nullptr) {
      c = ctl;
      Serial.printf("Controle conectado: %s\n", ctl->getModelName().c_str());
      ctl->setColorLED(0, 0, 255);
      ctl->playDualRumble(0, 150, 0x60, 0x60);
      return;
    }
  }
  Serial.println("Sem espaço para mais controles");
}

void aoDesconectar(ControllerPtr ctl) {
  for (auto& c : controles)
    if (c == ctl) c = nullptr;
  Serial.println("Controle desconectado");
}

float zonaMorta(int32_t v) {
  float f = v / 512.0f;
  if (fabsf(f) < 0.18f) return 0;
  return constrain(f, -1.0f, 1.0f);
}

void lerEntrada() {
  in.ant = in.btn;
  in.btn = 0;
  in.x = in.y = 0;

  BP32.update();
  for (auto c : controles) {
    if (!c || !c->isConnected() || !c->isGamepad()) continue;
    float fx = zonaMorta(c->axisX());
    float fy = zonaMorta(c->axisY());
    uint8_t d = c->dpad();
    if (d & DPAD_LEFT) fx = -1;
    if (d & DPAD_RIGHT) fx = 1;
    if (d & DPAD_UP) fy = -1;
    if (d & DPAD_DOWN) fy = 1;
    in.x += fx;
    in.y += fy;
    if (c->a() || c->r1() || c->r2()) in.btn |= BTN_TIRO;
    if (c->miscStart()) in.btn |= BTN_START;
  }
  in.x = constrain(in.x, -1.0f, 1.0f);
  in.y = constrain(in.y, -1.0f, 1.0f);

  int32_t tx, ty;
  in.toque = lcd.getTouch(&tx, &ty) > 0;
  if (in.toque) {
    in.tx = tx;
    in.ty = ty;
    in.btn |= BTN_TIRO;  // tocar também atira / confirma
  }
}

void vibrar(uint16_t ms, uint8_t fraco, uint8_t forte) {
  if (auto c = controleAtivo()) c->playDualRumble(0, ms, fraco, forte);
}

void corDoControle(uint8_t r, uint8_t g, uint8_t b) {
  if (auto c = controleAtivo()) c->setColorLED(r, g, b);
}

// ---------------------------------------------------------------------
// Objetos do jogo
// ---------------------------------------------------------------------
struct Nave {
  float x, y;
  float recarga;
  float invencivel;
  int vidas;
} nave;

struct Tiro {
  bool ativo;
  float x, y, vx, vy;
};
constexpr int MAX_TIROS = 16, MAX_TIROS_INIM = 20;
Tiro tiros[MAX_TIROS];
Tiro tirosInim[MAX_TIROS_INIM];

enum TipoInimigo : uint8_t { DRONE, CACA, TANQUE };
struct Inimigo {
  bool ativo;
  TipoInimigo tipo;
  float x, y, vx, vy, t, recarga;
  int vida;
  float flash;
};
constexpr int MAX_INIM = 14;
Inimigo inimigos[MAX_INIM];

struct Particula {
  float x, y, vx, vy, vida;
  uint32_t cor;
};
constexpr int MAX_PART = 60;
Particula parts[MAX_PART];

struct Estrela {
  float x, y;
  uint8_t camada;
};
constexpr int MAX_ESTRELAS = 48;
Estrela estrelas[MAX_ESTRELAS];

enum Estado { TITULO, JOGANDO, PAUSADO, FIM };
Estado estado = TITULO;
uint32_t pontos = 0, recorde = 0;
float tempoSpawn = 0, tempoEstado = 0, tremor = 0;
int nivel = 1;
Preferences prefs;

float rnd(float a, float b) { return a + (b - a) * (esp_random() / 4294967295.0f); }

bool colide(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
  return fabsf(ax - bx) * 2 < (aw + bw) && fabsf(ay - by) * 2 < (ah + bh);
}

void tamanhoInimigo(const Inimigo& e, float& w, float& h) {
  switch (e.tipo) {
    case DRONE: w = 14; h = 12; break;
    case CACA: w = 18; h = 14; break;
    default: w = 28; h = 20; break;
  }
}

void explosao(float x, float y, uint32_t cor, int n) {
  for (auto& p : parts) {
    if (n <= 0) break;
    if (p.vida > 0) continue;
    float a = rnd(0, 6.283f), v = rnd(30, 140);
    p = {x, y, cosf(a) * v, sinf(a) * v, rnd(0.3f, 0.8f), (esp_random() & 1) ? cor : COR_FOGO2};
    n--;
  }
}

void atualizarLuzes() {
  // Lightbar do controle mostra as vidas
  if (estado == JOGANDO) {
    if (nave.vidas >= 3) corDoControle(0, 255, 60);
    else if (nave.vidas == 2) corDoControle(255, 180, 0);
    else corDoControle(255, 0, 0);
  } else {
    corDoControle(0, 0, 255);
  }
}

void novoJogo() {
  nave = {W / 2.0f, H - 30.0f, 0, 2.0f, 3};
  for (auto& t : tiros) t.ativo = false;
  for (auto& t : tirosInim) t.ativo = false;
  for (auto& e : inimigos) e.ativo = false;
  for (auto& p : parts) p.vida = 0;
  pontos = 0;
  nivel = 1;
  tempoSpawn = 1.0f;
  estado = JOGANDO;
  tempoEstado = 0;
  atualizarLuzes();
}

void criarInimigo() {
  for (auto& e : inimigos) {
    if (e.ativo) continue;
    float r = rnd(0, 1);
    e = {};
    e.ativo = true;
    e.y = -20;
    e.x = rnd(20, W - 20);
    e.t = rnd(0, 6.28f);
    if (nivel >= 4 && r < 0.15f) {
      e.tipo = TANQUE; e.vida = 5; e.vy = 25 + nivel * 2; e.recarga = rnd(1, 2);
    } else if (nivel >= 2 && r < 0.45f) {
      e.tipo = CACA; e.vida = 2; e.vy = 55 + nivel * 4; e.vx = rnd(-60, 60); e.recarga = rnd(0.8f, 2);
    } else {
      e.tipo = DRONE; e.vida = 1; e.vy = 60 + nivel * 6;
    }
    return;
  }
}

void inimigoAtira(const Inimigo& e, float velocidade) {
  for (auto& t : tirosInim) {
    if (t.ativo) continue;
    float dx = nave.x - e.x, dy = nave.y - e.y;
    float d = sqrtf(dx * dx + dy * dy);
    if (d < 1) d = 1;
    t = {true, e.x, e.y + 8, dx / d * velocidade, dy / d * velocidade};
    return;
  }
}

void perderVida() {
  nave.vidas--;
  nave.invencivel = 2.0f;
  tremor = 0.35f;
  explosao(nave.x, nave.y, COR_NAVE, 25);
  vibrar(400, 0xC0, 0xFF);
  if (nave.vidas <= 0) {
    estado = FIM;
    tempoEstado = 0;
    explosao(nave.x, nave.y, COR_FOGO1, 40);
    vibrar(900, 0xFF, 0xFF);
    if (pontos > recorde) {
      recorde = pontos;
      prefs.putUInt("recorde", recorde);
    }
  }
  atualizarLuzes();
}

// ---------------------------------------------------------------------
// Atualização
// ---------------------------------------------------------------------
void atualizarEstrelas(float dt, float velocidade) {
  for (auto& s : estrelas) {
    s.y += (20 + s.camada * 35) * velocidade * dt;
    if (s.y > H) {
      s.y -= H;
      s.x = rnd(0, W);
    }
  }
}

void atualizarParticulas(float dt) {
  for (auto& p : parts) {
    if (p.vida <= 0) continue;
    p.x += p.vx * dt;
    p.y += p.vy * dt;
    p.vx *= 0.96f;
    p.vy *= 0.96f;
    p.vida -= dt;
  }
}

void atualizarJogo(float dt) {
  if (in.apertou(BTN_START)) {
    estado = PAUSADO;
    return;
  }

  // Movimento da nave
  constexpr float VEL = 170;
  if (in.toque) {
    // Touch: nave segue o dedo (um pouco acima, para o dedo não cobrir)
    float alvoX = in.tx, alvoY = in.ty - 25;
    nave.x += constrain(alvoX - nave.x, -VEL * dt, VEL * dt);
    nave.y += constrain(alvoY - nave.y, -VEL * dt, VEL * dt);
  } else {
    nave.x += in.x * VEL * dt;
    nave.y += in.y * VEL * dt;
  }
  nave.x = constrain(nave.x, 10.0f, W - 10.0f);
  nave.y = constrain(nave.y, 60.0f, H - 12.0f);

  // Tiro
  nave.recarga -= dt;
  if ((in.btn & BTN_TIRO) && nave.recarga <= 0) {
    nave.recarga = 0.16f;
    int disparos = nivel >= 5 ? 2 : 1;
    float off = disparos == 2 ? 6 : 0;
    for (auto& t : tiros) {
      if (t.ativo) continue;
      t = {true, nave.x - off, nave.y - 10, 0, -340};
      if (--disparos == 0) break;
      off = -off;
    }
  }
  if (nave.invencivel > 0) nave.invencivel -= dt;

  for (auto& t : tiros) {
    if (!t.ativo) continue;
    t.y += t.vy * dt;
    if (t.y < -10) t.ativo = false;
  }
  for (auto& t : tirosInim) {
    if (!t.ativo) continue;
    t.x += t.vx * dt;
    t.y += t.vy * dt;
    if (t.y > H + 5 || t.y < -10 || t.x < -5 || t.x > W + 5) t.ativo = false;
    else if (nave.invencivel <= 0 && colide(t.x, t.y, 4, 4, nave.x, nave.y, 14, 14)) {
      t.ativo = false;
      perderVida();
      if (estado != JOGANDO) return;
    }
  }

  // Inimigos
  nivel = 1 + pontos / 400;
  tempoSpawn -= dt;
  if (tempoSpawn <= 0) {
    criarInimigo();
    tempoSpawn = max(0.3f, 1.3f - nivel * 0.1f) * rnd(0.6f, 1.2f);
  }

  for (auto& e : inimigos) {
    if (!e.ativo) continue;
    e.t += dt;
    if (e.flash > 0) e.flash -= dt;
    e.y += e.vy * dt;
    if (e.tipo == DRONE) e.x += sinf(e.t * 3) * 60 * dt;
    else {
      e.x += e.vx * dt;
      if (e.x < 12 || e.x > W - 12) e.vx = -e.vx;
    }
    if (e.tipo != DRONE && e.y > 0 && e.y < H * 0.6f) {
      e.recarga -= dt;
      if (e.recarga <= 0) {
        e.recarga = e.tipo == TANQUE ? rnd(0.8f, 1.5f) : rnd(1.5f, 3.0f);
        inimigoAtira(e, 110 + nivel * 8);
      }
    }
    if (e.y > H + 20) {
      e.ativo = false;
      continue;
    }

    float w, h;
    tamanhoInimigo(e, w, h);

    for (auto& t : tiros) {
      if (!t.ativo || !colide(t.x, t.y, 3, 8, e.x, e.y, w, h)) continue;
      t.ativo = false;
      e.vida--;
      e.flash = 0.08f;
      if (e.vida <= 0) {
        e.ativo = false;
        uint32_t cor = e.tipo == DRONE ? COR_DRONE : e.tipo == CACA ? COR_CACA : COR_TANQUE;
        explosao(e.x, e.y, cor, e.tipo == TANQUE ? 30 : 14);
        pontos += e.tipo == DRONE ? 10 : e.tipo == CACA ? 25 : 80;
        if (e.tipo == TANQUE) {
          vibrar(200, 0x80, 0xA0);
          tremor = 0.2f;
        } else {
          vibrar(60, 0x50, 0);
        }
        break;
      }
    }

    if (e.ativo && nave.invencivel <= 0 && colide(e.x, e.y, w, h, nave.x, nave.y, 14, 14)) {
      e.ativo = false;
      explosao(e.x, e.y, COR_FOGO1, 15);
      perderVida();
      if (estado != JOGANDO) return;
    }
  }
}

void atualizar(float dt) {
  tempoEstado += dt;
  if (tremor > 0) tremor -= dt;
  atualizarParticulas(dt);

  switch (estado) {
    case TITULO:
      atualizarEstrelas(dt, 0.6f);
      if (in.apertou(BTN_TIRO) || in.apertou(BTN_START)) novoJogo();
      break;
    case JOGANDO:
      atualizarEstrelas(dt, 1.0f);
      atualizarJogo(dt);
      break;
    case PAUSADO:
      if (in.apertou(BTN_START) || (in.toque && in.apertou(BTN_TIRO))) estado = JOGANDO;
      break;
    case FIM:
      atualizarEstrelas(dt, 0.3f);
      if (tempoEstado > 1.2f && (in.apertou(BTN_TIRO) || in.apertou(BTN_START))) {
        estado = TITULO;
        tempoEstado = 0;
        atualizarLuzes();
      }
      break;
  }
}

// ---------------------------------------------------------------------
// Desenho (tudo desenhado no sprite com deslocamento "oy" da faixa)
// ---------------------------------------------------------------------
inline int Y(float y) { return (int)y - oy; }

void textoCentro(const char* s, int y, uint32_t cor, float tam) {
  canvas.setTextSize(tam);
  canvas.setTextColor(cor);
  canvas.setTextDatum(textdatum_t::top_center);
  canvas.drawString(s, W / 2, Y(y));
}

void desenharNave(float x, float y, uint32_t cor, bool fogo) {
  int ix = x, iy = Y(y);
  if (fogo) {
    int f = 4 + (millis() / 40) % 4;
    canvas.fillTriangle(ix - 4, iy + 7, ix + 4, iy + 7, ix, iy + 7 + f, COR_FOGO1);
    canvas.fillTriangle(ix - 2, iy + 7, ix + 2, iy + 7, ix, iy + 5 + f, COR_FOGO2);
  }
  canvas.fillTriangle(ix, iy - 10, ix - 10, iy + 8, ix + 10, iy + 8, cor);
  canvas.fillTriangle(ix - 10, iy + 8, ix - 13, iy + 2, ix - 6, iy + 2, cor);
  canvas.fillTriangle(ix + 10, iy + 8, ix + 13, iy + 2, ix + 6, iy + 2, cor);
  canvas.fillCircle(ix, iy, 3, COR_CABINE);
}

void desenharInimigo(const Inimigo& e) {
  int x = e.x, y = Y(e.y);
  bool f = e.flash > 0;
  switch (e.tipo) {
    case DRONE: {
      uint32_t c = f ? 0xFFFFFF : COR_DRONE;
      canvas.fillTriangle(x - 7, y - 6, x + 7, y - 6, x, y + 6, c);
      canvas.fillCircle(x, y - 2, 2, COR_FUNDO);
      break;
    }
    case CACA: {
      uint32_t c = f ? 0xFFFFFF : COR_CACA;
      canvas.fillRect(x - 3, y - 7, 6, 14, c);
      canvas.fillTriangle(x - 9, y - 5, x - 3, y - 5, x - 3, y + 6, c);
      canvas.fillTriangle(x + 9, y - 5, x + 3, y - 5, x + 3, y + 6, c);
      canvas.fillRect(x - 1, y + 2, 2, 4, 0xFF2020);
      break;
    }
    case TANQUE: {
      uint32_t c = f ? 0xFFFFFF : COR_TANQUE;
      canvas.fillRoundRect(x - 14, y - 10, 28, 16, 4, c);
      canvas.fillRect(x - 3, y + 4, 6, 7, c);
      canvas.fillCircle(x, y - 2, 4, 0x204010);
      // barra de vida
      canvas.fillRect(x - 12, y - 14, 24, 2, 0x400000);
      canvas.fillRect(x - 12, y - 14, e.vida * 24 / 5, 2, 0xFF3030);
      break;
    }
  }
}

void desenharHUD() {
  char buf[32];
  canvas.setTextSize(1);
  canvas.setTextDatum(textdatum_t::top_left);
  canvas.setTextColor(COR_TEXTO);
  snprintf(buf, sizeof(buf), "PONTOS %06lu", (unsigned long)pontos);
  canvas.drawString(buf, 4, Y(4));
  canvas.setTextDatum(textdatum_t::top_center);
  canvas.setTextColor(COR_APAGADO);
  snprintf(buf, sizeof(buf), "NIVEL %d", nivel);
  canvas.drawString(buf, W / 2, Y(4));
  for (int i = 0; i < nave.vidas; i++) {
    int x = W - 10 - i * 14, y = Y(8);
    canvas.fillTriangle(x, y - 5, x - 5, y + 4, x + 5, y + 4, COR_NAVE);
  }
}

void desenharStatusControle(int y) {
  auto c = controleAtivo();
  if (c) {
    String s = "Controle: " + c->getModelName();
    textoCentro(s.c_str(), y, 0x40FF80, 1);
  } else {
    textoCentro("Nenhum controle conectado", y, COR_APAGADO, 1);
    textoCentro("Pareie: segure SHARE + PS", y + 12, COR_APAGADO, 1);
  }
}

void desenharCena() {
  canvas.fillScreen(COR_FUNDO);

  for (auto& s : estrelas) {
    static const uint32_t cores[3] = {0x404060, 0x8080A0, 0xFFFFFF};
    canvas.drawPixel((int)s.x, Y(s.y), cores[s.camada]);
    if (s.camada == 2) canvas.drawPixel((int)s.x, Y(s.y) + 1, cores[1]);
  }

  if (estado == JOGANDO || estado == PAUSADO || estado == FIM) {
    for (auto& e : inimigos)
      if (e.ativo) desenharInimigo(e);
    for (auto& t : tiros)
      if (t.ativo) canvas.fillRect((int)t.x - 1, Y(t.y) - 4, 3, 8, COR_TIRO);
    for (auto& t : tirosInim)
      if (t.ativo) canvas.fillCircle((int)t.x, Y(t.y), 2, COR_TIRO_INIMIGO);
    bool piscando = nave.invencivel > 0 && ((millis() / 80) % 2);
    if (estado != FIM && !piscando) desenharNave(nave.x, nave.y, COR_NAVE, true);
  }

  for (auto& p : parts)
    if (p.vida > 0) canvas.fillRect((int)p.x, Y(p.y), p.vida > 0.4f ? 2 : 1, p.vida > 0.4f ? 2 : 1, p.cor);

  char buf[40];
  switch (estado) {
    case TITULO:
      textoCentro("NAVE ESTELAR", 50, COR_DESTAQUE, 3);
      desenharNave(W / 2, 120 + sinf(millis() / 300.0f) * 4, COR_NAVE, true);
      if ((millis() / 500) % 2) textoCentro("Aperte X ou toque na tela", 155, COR_TEXTO, 1);
      snprintf(buf, sizeof(buf), "Recorde: %lu", (unsigned long)recorde);
      textoCentro(buf, 175, COR_APAGADO, 1);
      desenharStatusControle(200);
      break;
    case JOGANDO:
      desenharHUD();
      break;
    case PAUSADO:
      desenharHUD();
      textoCentro("PAUSA", 95, COR_DESTAQUE, 3);
      textoCentro("OPTIONS para continuar", 130, COR_TEXTO, 1);
      break;
    case FIM:
      desenharHUD();
      textoCentro("FIM DE JOGO", 80, 0xFF4040, 3);
      snprintf(buf, sizeof(buf), "Pontos: %lu", (unsigned long)pontos);
      textoCentro(buf, 120, COR_TEXTO, 2);
      if (pontos >= recorde && pontos > 0) textoCentro("NOVO RECORDE!", 145, COR_DESTAQUE, 1);
      if (tempoEstado > 1.2f) textoCentro("Aperte X para continuar", 170, COR_APAGADO, 1);
      break;
  }
}

void renderizar() {
  int dx = 0, dy = 0;
  if (tremor > 0) {
    dx = (int)rnd(-3, 3);
    dy = (int)rnd(-3, 3);
  }
  for (int y0 = 0; y0 < H; y0 += bandH) {
    oy = y0 - dy;
    desenharCena();
    canvas.pushSprite(dx, y0);
  }
}

// ---------------------------------------------------------------------
// setup / loop
// ---------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  pinMode(LED_R, OUTPUT);
  pinMode(LED_G, OUTPUT);
  pinMode(LED_B, OUTPUT);
  digitalWrite(LED_R, HIGH);
  digitalWrite(LED_G, HIGH);
  digitalWrite(LED_B, HIGH);
  pinMode(PINO_BOOT, INPUT_PULLUP);

  lcd.init();
  lcd.setRotation(1);  // paisagem 320x240
  lcd.setBrightness(200);
  lcd.fillScreen(TFT_BLACK);

  // Sprite em 8 bits/pixel. Aloca ANTES do Bluetooth para garantir memória.
  // Se não houver RAM para a tela inteira, renderiza em faixas menores.
  canvas.setColorDepth(8);
  canvas.setPsram(false);
  for (int h : {240, 120, 80, 60, 40}) {
    if (canvas.createSprite(W, h)) {
      bandH = h;
      break;
    }
  }
  Serial.printf("Faixa de render: %d linhas, heap livre: %u\n", bandH, ESP.getFreeHeap());

  prefs.begin("nave", false);
  recorde = prefs.getUInt("recorde", 0);

  for (auto& s : estrelas) s = {rnd(0, W), rnd(0, H), (uint8_t)(esp_random() % 3)};

  BP32.setup(&aoConectar, &aoDesconectar);
  BP32.enableVirtualDevice(false);
  if (digitalRead(PINO_BOOT) == LOW) {
    Serial.println("BOOT pressionado: esquecendo controles pareados");
    BP32.forgetBluetoothKeys();
  }
  Serial.printf("Bluepad32 %s | heap livre: %u\n", BP32.firmwareVersion(), ESP.getFreeHeap());
}

void loop() {
  static uint32_t ultimo = micros();
  uint32_t agora = micros();
  float dt = (agora - ultimo) / 1e6f;
  ultimo = agora;
  if (dt > 0.05f) dt = 0.05f;

  lerEntrada();
  atualizar(dt);
  renderizar();

  // LED da placa: verde = controle conectado, azul piscando = aguardando
  bool temControle = controleAtivo() != nullptr;
  digitalWrite(LED_G, temControle ? LOW : HIGH);
  digitalWrite(LED_B, (!temControle && (millis() / 500) % 2) ? LOW : HIGH);

  // Limita a ~60 FPS e dá tempo para a pilha Bluetooth
  uint32_t gasto = (micros() - agora) / 1000;
  delay(gasto < 16 ? 16 - gasto : 1);
}
