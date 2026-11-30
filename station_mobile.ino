/*
  =====================================================================
   STATION MOBILE DE MESURE ENVIRONNEMENTALE
   Carte : Arduino UNO R4 WiFi
  =====================================================================

  Ce que fait le programme :
    1. Il lit les capteurs en continu pendant 20 secondes.
    2. Il calcule la MOYENNE de chaque mesure sur ces 20 secondes.
    3. Il lit la position GPS (phrases NMEA "GGA").
    4. Toutes les 20 s, SI le GPS a une position, il envoie les moyennes
       et la position sur ThingSpeak (par le WiFi du téléphone).

  Câblage (ne pas changer) :
    DHT22   (température / humidité) : OUT -> D4
    KY-037  (bruit, valeur relative)  : AO  -> A0
    GPS NEO-6M                        : TX  -> D0  (Serial1, 9600 bauds)
    SDS011  (particules PM2.5 / PM10) : TXD -> D8  (SoftwareSerial, 9600 bauds)
    Tous les capteurs : + -> 5V, - -> GND

  Canal ThingSpeak :
    field1 = température (°C)       field4 = PM10 (µg/m³)
    field2 = humidité (%)           field5 = bruit (valeur relative 0-1023)
    field3 = PM2.5 (µg/m³)          field6 = nombre de satellites GPS
    + latitude / longitude de chaque mesure

  Bibliothèque à installer : "DHT sensor library" (Adafruit)
  (WiFiS3 et SoftwareSerial sont déjà inclus avec la carte UNO R4.)
*/

#include <WiFiS3.h>          // WiFi de la carte UNO R4 WiFi
#include <SoftwareSerial.h>  // port série "logiciel" pour le SDS011
#include <DHT.h>             // capteur DHT22

// Nos clés secrètes (nom du WiFi, mot de passe, clé ThingSpeak).
// Ce fichier n'est PAS publié sur GitHub (voir .gitignore).
// S'il manque : copier "secrets_exemple.h", le renommer "secrets.h"
// et le remplir.
#include "secrets.h"

// ---------------------------------------------------------------------
// Réglages
// ---------------------------------------------------------------------
const unsigned long PERIODE_ENVOI_MS   = 20000;  // envoi toutes les 20 s (ThingSpeak gratuit : minimum 15 s)
const unsigned long PERIODE_DHT_MS     = 2000;   // le DHT22 ne peut pas être lu plus vite que toutes les 2 s
const unsigned long PERIODE_BRUIT_MS   = 250;    // une mesure de bruit toutes les 0,25 s
const unsigned long FENETRE_BRUIT_MS   = 50;     // durée d'écoute pour une mesure de bruit
const unsigned long GPS_TROP_VIEUX_MS  = 5000;   // une position de plus de 5 s n'est plus valable
const unsigned long PERIODE_WIFI_MS    = 30000;  // si le WiFi est coupé, on réessaie toutes les 30 s

// ---------------------------------------------------------------------
// Broches
// ---------------------------------------------------------------------
const int PIN_DHT    = 4;   // DHT22 sur D4
const int PIN_MICRO  = A0;  // KY-037 sur A0
const int PIN_SDS_RX = 8;   // l'Arduino REÇOIT les données du SDS011 sur D8
const int PIN_SDS_TX = 9;   // SoftwareSerial demande aussi une broche d'envoi :
                            // D9 est réservée mais RIEN n'y est branché.

DHT dht(PIN_DHT, DHT22);
SoftwareSerial sds(PIN_SDS_RX, PIN_SDS_TX);
// Le GPS utilise "Serial1" (broche D0). "Serial" = câble USB vers l'ordinateur.

// ---------------------------------------------------------------------
// Sommes pour calculer les moyennes (remises à zéro après chaque envoi)
// moyenne = somme / nombre de mesures
// ---------------------------------------------------------------------
float sommeTemp = 0, sommeHum = 0, sommePm25 = 0, sommePm10 = 0, sommeBruit = 0;
int   nbTemp = 0,    nbHum = 0,    nbPm = 0,                     nbBruit = 0;

// ---------------------------------------------------------------------
// Dernière position GPS connue
// (double = nombre à virgule précis, utile pour garder 6 décimales)
// ---------------------------------------------------------------------
double gpsLatitude  = 0;
double gpsLongitude = 0;
int    gpsSatellites = 0;
bool   gpsAUnePosition = false;
unsigned long gpsHeureDernierePosition = 0;  // millis() de la dernière position valable

// Chronomètres (millis() = nombre de millisecondes depuis l'allumage)
unsigned long dernierEnvoi = 0;
unsigned long derniereLectureDht = 0;
unsigned long derniereMesureBruit = 0;
unsigned long dernierEssaiWifi = 0;

// =====================================================================
// SETUP : exécuté une seule fois à l'allumage
// =====================================================================
void setup() {
  Serial.begin(115200);    // moniteur série (régler aussi 115200 dans l'IDE)
  Serial1.begin(9600);     // GPS
  sds.begin(9600);         // SDS011
  dht.begin();

  delay(1500);  // laisse le temps d'ouvrir le moniteur série
  Serial.println();
  Serial.println(F("=== Station mobile : démarrage ==="));

  connecterWifi();

  dernierEnvoi = millis();
}

// =====================================================================
// LOOP : exécuté en boucle, sans fin
// Important : on ne fait jamais de longue pause (delay) ici, sinon on
// perdrait des données du GPS et du SDS011 qui arrivent en continu.
// =====================================================================
void loop() {
  unsigned long maintenant = millis();

  lireGps();     // lit les caractères arrivés du GPS
  lireSds011();  // lit les octets arrivés du SDS011

  // DHT22 : une lecture toutes les 2 s
  if (maintenant - derniereLectureDht >= PERIODE_DHT_MS) {
    derniereLectureDht = maintenant;
    lireDht();
  }

  // Micro : une mesure de bruit toutes les 0,25 s
  if (maintenant - derniereMesureBruit >= PERIODE_BRUIT_MS) {
    derniereMesureBruit = maintenant;
    mesurerBruit();
  }

  // Toutes les 20 s : on envoie (ou pas) puis on recommence les moyennes
  if (maintenant - dernierEnvoi >= PERIODE_ENVOI_MS) {
    dernierEnvoi = maintenant;
    envoyerSiPossible();
    remettreMoyennesAZero();
  }

  // Si le WiFi a été perdu (téléphone trop loin...), on réessaie de temps en temps
  if (WiFi.status() != WL_CONNECTED && maintenant - dernierEssaiWifi >= PERIODE_WIFI_MS) {
    connecterWifi();
  }
}

// =====================================================================
// WiFi
// =====================================================================
void connecterWifi() {
  dernierEssaiWifi = millis();
  Serial.print(F("Connexion au WiFi "));
  Serial.print(WIFI_NOM);
  Serial.print(F(" ... "));

  WiFi.begin(WIFI_NOM, WIFI_MOT_DE_PASSE);

  // On attend au maximum 10 s, en continuant à lire le GPS et le SDS011
  unsigned long debut = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - debut < 10000) {
    lireGps();
    lireSds011();
    delay(10);
  }

  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(F("OK"));
  } else {
    Serial.println(F("échec (on réessaiera plus tard)"));
  }
}

// =====================================================================
// DHT22 : température et humidité
// =====================================================================
void lireDht() {
  float t = dht.readTemperature();  // en °C
  float h = dht.readHumidity();     // en %

  // isnan = "is not a number" : la lecture a raté, on l'ignore
  if (!isnan(t)) { sommeTemp += t; nbTemp++; }
  if (!isnan(h)) { sommeHum  += h; nbHum++;  }
}

// =====================================================================
// KY-037 : bruit (valeur relative, PAS des décibels)
// Le son fait vibrer la tension autour d'une valeur moyenne.
// Plus c'est bruyant, plus l'écart entre le minimum et le maximum
// est grand. On mesure cet écart ("crête à crête") pendant 50 ms.
// =====================================================================
void mesurerBruit() {
  int minimum = 1023;
  int maximum = 0;
  unsigned long debut = millis();

  while (millis() - debut < FENETRE_BRUIT_MS) {
    int v = analogRead(PIN_MICRO);  // valeur de 0 à 1023
    if (v < minimum) minimum = v;
    if (v > maximum) maximum = v;
  }

  sommeBruit += (maximum - minimum);
  nbBruit++;
}

// =====================================================================
// SDS011 : particules fines
// Le capteur envoie toutes les secondes un message de 10 octets :
//   AA C0 PM25bas PM25haut PM10bas PM10haut ID1 ID2 CHECKSUM AB
// PM2.5 = (PM25haut * 256 + PM25bas) / 10   en µg/m³ (pareil pour PM10)
// CHECKSUM = somme des octets 2 à 7, en gardant seulement 8 bits.
// =====================================================================
uint8_t trameSds[10];
int     positionSds = 0;

void lireSds011() {
  while (sds.available() > 0) {
    uint8_t octet = sds.read();

    // On attend le début d'un message (0xAA) avant de remplir la trame
    if (positionSds == 0 && octet != 0xAA) continue;
    // Le 2e octet doit être 0xC0, sinon on recommence
    if (positionSds == 1 && octet != 0xC0) { positionSds = 0; continue; }

    trameSds[positionSds] = octet;
    positionSds++;

    if (positionSds == 10) {   // trame complète
      positionSds = 0;

      uint8_t checksum = 0;
      for (int i = 2; i <= 7; i++) checksum += trameSds[i];

      // On garde la mesure seulement si la trame est intacte
      if (trameSds[9] == 0xAB && checksum == trameSds[8]) {
        float pm25 = (trameSds[3] * 256 + trameSds[2]) / 10.0;
        float pm10 = (trameSds[5] * 256 + trameSds[4]) / 10.0;
        sommePm25 += pm25;
        sommePm10 += pm10;
        nbPm++;
      }
    }
  }
}

// =====================================================================
// GPS NEO-6M : on lit les phrases NMEA ligne par ligne.
// On utilise la phrase GGA, par exemple :
// $GPGGA,123519,4807.038,N,01131.000,E,1,08,0.9,545.4,M,46.9,M,,*47
//          heure  latitude  longitude fix sat ...
// =====================================================================
char ligneGps[100];
int  longueurLigneGps = 0;

void lireGps() {
  while (Serial1.available() > 0) {
    char c = Serial1.read();

    if (c == '\n') {                 // fin de ligne : on analyse la phrase
      ligneGps[longueurLigneGps] = '\0';
      analyserPhraseGps(ligneGps);
      longueurLigneGps = 0;
    } else if (c != '\r') {
      if (longueurLigneGps < (int)sizeof(ligneGps) - 1) {
        ligneGps[longueurLigneGps++] = c;
      } else {
        longueurLigneGps = 0;        // ligne trop longue = abîmée, on jette
      }
    }
  }

  // Si on n'a plus reçu de position depuis 5 s, elle n'est plus valable
  if (gpsAUnePosition && millis() - gpsHeureDernierePosition > GPS_TROP_VIEUX_MS) {
    gpsAUnePosition = false;
  }
}

// Vérifie le checksum NMEA : XOR de tous les caractères entre '$' et '*'
bool phraseGpsValide(const char* phrase) {
  if (phrase[0] != '$') return false;
  const char* etoile = strchr(phrase, '*');
  if (etoile == NULL) return false;

  uint8_t calcul = 0;
  for (const char* p = phrase + 1; p < etoile; p++) calcul ^= *p;

  uint8_t recu = (uint8_t)strtol(etoile + 1, NULL, 16);
  return calcul == recu;
}

// Convertit "4807.038" (degrés + minutes) en degrés décimaux : 48 + 7.038/60
double nmeaVersDegres(const char* texte) {
  double valeur  = atof(texte);
  int    degres  = (int)(valeur / 100);
  double minutes = valeur - degres * 100;
  return degres + minutes / 60.0;
}

void analyserPhraseGps(char* phrase) {
  // Les NEO-6M envoient "$GPGGA" ; d'autres modules envoient "$GNGGA"
  if (strncmp(phrase + 3, "GGA", 3) != 0) return;
  if (!phraseGpsValide(phrase)) return;

  // On découpe la phrase aux virgules. On n'utilise pas strtok car il
  // saute les champs vides (",,") et on se tromperait de champ.
  char* champs[15];
  int nbChamps = 0;
  char* p = phrase;
  champs[nbChamps++] = p;
  while (*p != '\0' && *p != '*' && nbChamps < 15) {
    if (*p == ',') {
      *p = '\0';
      champs[nbChamps++] = p + 1;
    }
    p++;
  }
  *p = '\0';  // coupe le "*checksum" du dernier champ
  if (nbChamps < 8) return;

  // champs[2] latitude, [3] N/S, [4] longitude, [5] E/O, [6] qualité, [7] satellites
  int qualiteFix = atoi(champs[6]);   // 0 = pas de position
  gpsSatellites  = atoi(champs[7]);

  if (qualiteFix == 0 || champs[2][0] == '\0' || champs[4][0] == '\0') return;

  double lat = nmeaVersDegres(champs[2]);
  double lon = nmeaVersDegres(champs[4]);
  if (champs[3][0] == 'S') lat = -lat;   // hémisphère sud
  if (champs[5][0] == 'W') lon = -lon;   // ouest de Greenwich

  gpsLatitude  = lat;
  gpsLongitude = lon;
  gpsAUnePosition = true;
  gpsHeureDernierePosition = millis();
}

// =====================================================================
// Envoi vers ThingSpeak
// =====================================================================
void remettreMoyennesAZero() {
  sommeTemp = sommeHum = sommePm25 = sommePm10 = sommeBruit = 0;
  nbTemp = nbHum = nbPm = nbBruit = 0;
}

void envoyerSiPossible() {
  // Affichage des moyennes dans le moniteur série (pratique pour tester)
  Serial.println(F("------------------------------------------"));
  Serial.print(F("Mesures sur 20 s : DHT=")); Serial.print(nbTemp);
  Serial.print(F(" SDS=")); Serial.print(nbPm);
  Serial.print(F(" bruit=")); Serial.println(nbBruit);
  if (nbTemp > 0) { Serial.print(F("Temperature : ")); Serial.println(sommeTemp / nbTemp, 1); }
  if (nbHum  > 0) { Serial.print(F("Humidite    : ")); Serial.println(sommeHum / nbHum, 1); }
  if (nbPm   > 0) { Serial.print(F("PM2.5       : ")); Serial.println(sommePm25 / nbPm, 1);
                    Serial.print(F("PM10        : ")); Serial.println(sommePm10 / nbPm, 1); }
  if (nbBruit> 0) { Serial.print(F("Bruit       : ")); Serial.println(sommeBruit / nbBruit, 0); }
  Serial.print(F("Satellites  : ")); Serial.println(gpsSatellites);

  if (!gpsAUnePosition) {
    Serial.println(F("Pas de position GPS -> pas d'envoi (aller dehors, attendre)"));
    return;
  }
  Serial.print(F("Position    : "));
  Serial.print(gpsLatitude, 6); Serial.print(F(", ")); Serial.println(gpsLongitude, 6);

  if (WiFi.status() != WL_CONNECTED) {
    Serial.println(F("Pas de WiFi -> pas d'envoi"));
    return;
  }

  // On construit l'adresse de la requête. Un field sans mesure valable
  // n'est pas envoyé (il restera vide sur ThingSpeak, au lieu d'un faux 0).
  String url = "/update?api_key=";
  url += THINGSPEAK_CLE_ECRITURE;
  if (nbTemp > 0) url += "&field1=" + String(sommeTemp / nbTemp, 1);
  if (nbHum  > 0) url += "&field2=" + String(sommeHum / nbHum, 1);
  if (nbPm   > 0) url += "&field3=" + String(sommePm25 / nbPm, 1);
  if (nbPm   > 0) url += "&field4=" + String(sommePm10 / nbPm, 1);
  if (nbBruit> 0) url += "&field5=" + String(sommeBruit / nbBruit, 0);
  url += "&field6=" + String(gpsSatellites);
  url += "&lat="  + String(gpsLatitude, 6);
  url += "&long=" + String(gpsLongitude, 6);

  WiFiClient client;
  if (!client.connect("api.thingspeak.com", 80)) {
    Serial.println(F("Connexion à ThingSpeak impossible"));
    return;
  }

  client.print("GET " + url + " HTTP/1.1\r\n");
  client.print("Host: api.thingspeak.com\r\n");
  client.print("Connection: close\r\n\r\n");

  // On lit la réponse (5 s maximum). ThingSpeak répond le numéro de la
  // mesure enregistrée, ou "0" si elle a été refusée.
  String reponse = "";
  unsigned long debut = millis();
  while ((client.connected() || client.available()) && millis() - debut < 5000) {
    while (client.available()) reponse += (char)client.read();
    lireGps();
    lireSds011();
  }
  client.stop();

  // Le "corps" de la réponse est après la ligne vide (\r\n\r\n)
  int debutCorps = reponse.indexOf("\r\n\r\n");
  String corps = (debutCorps >= 0) ? reponse.substring(debutCorps + 4) : "";
  corps.trim();
  // Si le serveur envoie la réponse "en morceaux", la 1re ligne est une
  // taille ; le numéro de mesure est alors sur la ligne suivante.
  int retourLigne = corps.indexOf('\n');
  if (retourLigne >= 0 && reponse.indexOf("chunked") >= 0) {
    corps = corps.substring(retourLigne + 1);
  }
  long numero = corps.toInt();

  if (numero > 0) {
    Serial.print(F("Envoyé ! Mesure n° "));
    Serial.println(numero);
  } else {
    Serial.println(F("ThingSpeak a refusé la mesure (clé fausse ou envoi trop rapide ?)"));
  }
}
