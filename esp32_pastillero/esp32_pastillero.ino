/*
 * esp32_pastillero.ino
 */

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <UniversalTelegramBot.h>
#include <time.h>

/* Datos del Wi-Fi y del bot */
const char *WIFI_NOMBRE = "Secreto";
const char *WIFI_CLAVE = "Secreto";
#define BOT_TOKEN "Secreto" // te lo da @BotFather
#define CHAT_ID "Secreto"

#define RX_TIVA 16
#define TX_TIVA 17
#define T_ESTADO 3000UL // cada cuánto se manda WIFI:x
#define T_BOT 2000UL // cada cuánto se miran los mensajes nuevos del bot
#define T_HORA 3600000UL // cada cuánto se manda la hora

HardwareSerial Tiva(2);
WiFiClientSecure cliente;
UniversalTelegramBot bot(BOT_TOKEN, cliente);

String linea;
unsigned long t_estado = 0, t_bot = 0, t_hora = 0;
bool hora_enviada = false;

void setup()
{
  Serial.begin(115200); // monitor serie del PC, para depurar
  Tiva.setRxBufferSize(1024);
  Tiva.begin(115200, SERIAL_8N1, RX_TIVA, TX_TIVA);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_NOMBRE, WIFI_CLAVE);

  cliente.setInsecure();

  configTime(0, 0, "pool.ntp.org", "time.google.com"); // hora UTC (la Tiva pone la de España)
  Serial.println("Pastillero: ESP32 en marcha");
}

/* Lo que llega de la Tiva */
void atiende_tiva(String l)
{
  Serial.println("Tiva -> ESP32: " + l);
  if (l.startsWith("TG:")) {
    String txt = l.substring(3);
    txt.replace("|", "\n");
    bool ok = WiFi.status() == WL_CONNECTED && bot.sendMessage(CHAT_ID, txt, "");
    Tiva.print(ok ? "OK\n" : "ERR\n");
    Serial.println(String("Telegram ") + (ok ? "enviado: " : "ERROR: ") + txt);
  }
}

/* Lo que escribe el cuidador en el bot */
void atiende_bot(telegramMessage &m)
{
  if (m.chat_id != CHAT_ID) { // solo responde al cuidador
    bot.sendMessage(m.chat_id, "Este pastillero no es tuyo.", "");
    return;
  }
  String t = m.text;
  t.trim();
  t.toLowerCase();
  if (t.startsWith("/")) t = t.substring(1);
  if (t == "stock") {
    Tiva.print("CMD:stock\n");
  } else if (t == "estado") {
    Tiva.print("CMD:estado\n");
  } else {
    bot.sendMessage(CHAT_ID, "Hola. Puedes escribirme:\n"
                             "stock - cuántas pastillas quedan\n"
                             "estado - próxima toma y cómo va la semana", "");
  }
}

void loop()
{
  unsigned long t = millis();
  bool wifi = WiFi.status() == WL_CONNECTED;

  if (t - t_estado > T_ESTADO) { // estado del Wi-Fi
    t_estado = t;
    Tiva.print(wifi ? "WIFI:1\n" : "WIFI:0\n");
    Serial.printf("Wi-Fi: %s (estado %d)\n", wifi ? "conectado" : "sin conexion", WiFi.status());
  }

  time_t ahora = time(nullptr); // hora NTP (vale 0 hasta que se sincroniza)
  if (ahora > 1700000000 && (!hora_enviada || t - t_hora > T_HORA)) {
    t_hora = t;
    hora_enviada = true;
    Tiva.printf("HORA:%lu\n", (unsigned long)ahora);
  }

  while (Tiva.available()) { // líneas de la Tiva
    char c = Tiva.read();
    if (c == '\n') {
      atiende_tiva(linea);
      linea = "";
    } else if (c != '\r' && linea.length() < 500) {
      linea += c;
    }
  }

  if (wifi && t - t_bot > T_BOT) { // mensajes nuevos del bot
    t_bot = t;
    int n = bot.getUpdates(bot.last_message_received + 1);
    while (n) {
      for (int i = 0; i < n; i++) atiende_bot(bot.messages[i]);
      n = bot.getUpdates(bot.last_message_received + 1);
    }
  }
}
