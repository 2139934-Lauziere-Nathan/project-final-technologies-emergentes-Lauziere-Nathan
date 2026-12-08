#include <Arduino.h>
#include <Wire.h>
#include <NimBLEDevice.h>

// les pin utiliser par les modules i2c
int sdaGamepad = 8;
int sclGamepad = 9;

// addresse i2c des module
int module1Adresse = 0x5A;
int module2Adresse = 0x5E;

// addresse des register des modules
int axe_Register = 0x10;
int boutton_register = 0x20;

const int nb_boutton = 5;

// centre "raw" des joystick
int centreJoystick = 128;

// valeur maximum d'un coter d'un axe d'un joystick le minimum est le meme en negatif
int MappingAxeMax = 32767;

int MappingAxeCentre = 16384;

#define DEVICE_NAME "ESP32_Dual_Stick"
#define SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define CHARACTERISTIC_UUID "6e400003-b5a3-f393-e0a9-e50e24dcca9e"
int PACKET_VALUE_COUNT = 5;

//le serveur est cree a CommencerBluetooth()
NimBLEServer *bleServer = nullptr;
NimBLECharacteristic *inputCharacteristic = nullptr;

// EtasModule est utiliser pour prepare les variables obtenus par les modules
struct EtasModule {
  int x;
  int y;
  bool buttons[nb_boutton];
};

// Packet est comme le nom l'indique, un packet, il assemble tout les variable a envoyer en une struct
struct Packet {
  int axe1x;
  int axe1y;

  int axe2x;
  int axe2y;

  bool buttons[10];
};


/*
    desc :  lecture d'une addresse d'un Register a l'adresse d'un module i2c
    param 
    (int) addresseModule : addresse du module i2c
    (int) addresseRegister : addresse du 
    retour : (int) la valeur retourner par le modue

*/
int LectureRegisterI2C(int addresseModule, int addresseRegister) {
  int valeur;
  // commence la comunication avec le module
  Wire.beginTransmission(addresseModule);
  // indique le Register a accedder (axe ou boutton)
  Wire.write(addresseRegister);
  // fin de l'ecriture
  Wire.endTransmission(true);
  // demande un retour du module, sur 1 byte
  Wire.requestFrom(addresseModule, 1);
  // lecture du retour du module
  valeur = Wire.read();
  return valeur;
}

/*
  desc : Ajuste la valeur d'un axe d'un joystic pour qu'il respecte les valeurs d'un controlleur xbox
  param : (int) initial : valeur "raw" d'un axe d'un joystick
  retour : (int) axeMapper est la variable qui contien la valeur mapper d'un axe
*/
int MappageDesAxe(int initial) {
  int axeMapper;
  if (initial < 128) {
  axeMapper = map(initial, 0, 128, -32767, 0);
} else {
  axeMapper = map(initial, 128, 255, 0, 32767);
}
  return axeMapper;
}


/*
    desc : utilise LectureRegister pour lire les valeurs et en retourne un module
    param : (int) addresseModule est l'addresse en hexadecimal du module
    retour : (EtasModule) retourne un struc du module contenant ses valeurs
*/
EtasModule readModule(int addresseModule) {
  // struct de module vide a remplire
  bool arrayvide = {};
  EtasModule moduleVide = {0, 0, arrayvide};

  int rawX = LectureRegisterI2C(addresseModule, axe_Register);
  int rawY = LectureRegisterI2C(addresseModule, axe_Register + 1);
  
  moduleVide.x = MappageDesAxe(rawX);
  moduleVide.y = MappageDesAxe(rawY);
 /*
  // pour tester la pression des bouttons
  for (int i = 0; i < nb_boutton; i++) {

    int rawButton = LectureRegisterI2C(addresseModule, boutton_register + i);

    Serial.print("Button ");
    Serial.print(i);
    Serial.print(":");
    Serial.println(rawButton);

}
*/
 
  for (int i = 0; i < nb_boutton; i++) {
    int rawButton = LectureRegisterI2C(addresseModule, boutton_register + i);
    if (rawButton >= 0) {
      /* je ne sais pas pourquois exactement mais la valeur de base d'un boutton est 8, quand il est presser il tombe a 0,
       quand il est maintenus il remonte a 6, ses pour sa que sa me prend une valeur en dessous de 7.
       ma theorie est que la chip sur le boutton distingue plusieur type de pression (rest, press, hold)
       */
      if (rawButton < 7)
      {
        moduleVide.buttons[i] = true;
      }
      else {
        moduleVide.buttons[i] = false;
      }
    }
 
  }

  return moduleVide;
}

/*
  desc : cree un packet a partire de deux EtasModule
  retour : (Packet) un scruct avec tout les donnes a envoyer au script python
*/
Packet CreationPacket() {
  // initialization de packet, les deux module et leur array
  Packet packet;
  bool arrayvide = {};
  EtasModule module1 = {MappingAxeCentre, MappingAxeCentre, arrayvide};
  EtasModule module2 = {MappingAxeCentre, MappingAxeCentre, arrayvide};

  // insertion des entres des modules
  module1 = readModule(module1Adresse);
  module2 = readModule(module2Adresse);
  // insertion des entre des modules -> packet
  packet.axe1x = module1.x;
  packet.axe1y = module1.y;

  packet.axe2x = module2.x;
  packet.axe2y = module2.y;

  for (int i = 0; i < nb_boutton; i++) {

    packet.buttons[i] = module1.buttons[i];

    packet.buttons[i + nb_boutton] = module2.buttons[i];

  }
 
  return packet;
}

/*
    desc : cree un serveur bluetooth avec NimbleDevice et publie sont UUID
    fonction inspire du setup() de lastMinuteEngineers : https://lastminuteengineers.com/esp32-nimble-arduino-tutorial/
*/
void CommencerBluetooth() {
  //applique un nom au serveur
  NimBLEDevice::init(DEVICE_NAME);
  // cree un serveur
  bleServer = NimBLEDevice::createServer();
  // cree un service
  NimBLEService *uartService = bleServer->createService(SERVICE_UUID);
  // ajoute les proprieter du serveur
  inputCharacteristic = uartService->createCharacteristic(
    // son uuid dicte le type de serveur, dans se cas nordic uart
    CHARACTERISTIC_UUID,
    // le type d'appele possible avec le periferique, notify est une communication a un sense, il doit y avoir un handshake, mais ses plutot la direction des packets, la manete ne recois pas d'information du script autre que une connection initialiser
    NIMBLE_PROPERTY::NOTIFY
  );
  // debute le service
  uartService->start();
  // configure et debute la publication du serveur
  NimBLEAdvertising *advertising = NimBLEDevice::getAdvertising();
  advertising->setName(DEVICE_NAME);
  advertising->addServiceUUID(SERVICE_UUID);
  advertising->enableScanResponse(true);
  advertising->start();
}

/*
  desc : envoier le contenus d'un Packet
  param : (packet) un packet remplis 
*/
void EnvoyerPacket(Packet packet) {

  // insert un instance de packet dans inputCharacteristic
  inputCharacteristic->setValue(packet);

  // envoie le packet
  inputCharacteristic->notify();
}

/*
  desc : initialise le bluetooth par la fonction CommencerBluetooth et initialize Wire pour le I2C
*/
void setup() {
  // uncomment pour tester les entres des boutton
  //Serial.begin(115200);

  Wire.begin(sdaGamepad, sclGamepad);

  CommencerBluetooth();
}


/*
    desc : la boucle, a chaque boucle verifie qu'il a plus que 0 connection, si oui, envoie le packet, puis un delay.
*/
void loop() {

  if (bleServer->getConnectedCount() > 0) {
      EnvoyerPacket(CreationPacket());   
  }


  delay(20);
}
