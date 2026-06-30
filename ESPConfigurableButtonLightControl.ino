#include <ESP8266WiFi.h>
#include <EEPROM.h>

// -------------------------- WIFI Config ------------------------------------
const char* ssid = "network";
const char* password = "password";

IPAddress localIp(192, 168, 0, 150);  
IPAddress gateway(192, 168, 0, 1);    
IPAddress subnet(255, 255, 255, 0);  
// ---------------------------------------------------------------------------


// -------------------------- Lights Config ----------------------------------
const int transition = 1000;
// ---------------------------------------------------------------------------


// --------------------- Config Listener Config ------------------------------
WiFiServer server(9998);
// ---------------------------------------------------------------------------


// ----------------------------------------- Init Dynamic Variables  --------------------------------------------
unsigned char serialByte = 0;
unsigned int lightCount = 0;
char** lightIPs;
unsigned char** buttonCommands = new unsigned char*[3];
int* buttonCommandsLengths = new int[3];
// ---------------------------------------------------------------------------


// ----------------------------------------- Init Static Variables  --------------------------------------------
int COMMANDS_LENGTHS_LOCATION = 520;
int COMMAND1_LOCATION = 1024;
int COMMAND2_LOCATION = 2048;
int COMMAND3_LOCATION = 3072;
int COMMAND_SAVEDATA_SIGNATURE_LOCATION = 512;

int COMMAND_LOCATIONS[] = {
    COMMAND1_LOCATION,
    COMMAND2_LOCATION,
    COMMAND3_LOCATION
};

int LIGHT_IP_CONFIG = 1;
int COMMAND_CONFIG = 2;
int MAX_COMMAND_LENGTH = 1024; 
// ---------------------------------------------------------------------------


// -------------------------------------- Light Communication Functions -----------------------------------------


unsigned char* getLength(int length){
    uint32_t len32 = static_cast<uint32_t>(length);
    unsigned char* len8s = reinterpret_cast<unsigned char*>(&len32);

    unsigned char* sendData = new unsigned char[4];
    sendData[0] = len8s[3];
    sendData[1] = len8s[2];
    sendData[2] = len8s[1];
    sendData[3] = len8s[0];
    
    return sendData;
}


unsigned char* encode(unsigned char* data, int length){

    unsigned char* encodedData = new unsigned char[length];
    unsigned char xorByte = 171;
    for(int i = 0; i < length; i++){
        encodedData[i] = data[i] ^ xorByte;
        xorByte = encodedData[i];
    }

    return encodedData;

}


// ------------------------------------------ EEPROM Functions ---------------------------------------------
// First 512 bytes of EEPROM is used for saving light IPs
// The rest is used for saving commands
// Total reserved = 4096b
// ------------------------------------------ EEPROM Functions ---------------------------------------------



// -------------------------------------- EEPROM Light IP Functions ----------------------------------------

bool checkForSaveData(){

  int b1 = EEPROM.read(0);
  int b2 = EEPROM.read(1);
  int b3 = EEPROM.read(2);
  int b4 = EEPROM.read(3);

  //Serial.println(EEPROM.read(0));
  //Serial.println(EEPROM.read(1));
  //Serial.println(EEPROM.read(2));
  //Serial.println(EEPROM.read(3));

  if(b1 == 107 && b2 == 108 && b3 == 99 && b4 == 115){
    return true;
  }

  return false;

}


void loadSaveData(){

  lightCount = (unsigned int) EEPROM.read(4);
  int currentAddr = 5;

  //init lightIPs
  lightIPs = new char*[lightCount];

  for(int i = 0; i < lightCount; i++){

    int currentByte = 46;
    int charCount = 0;
    char* ip = new char[16];

    while((currentByte >= 48 && currentByte <= 57) || currentByte == 46){
      unsigned char b = EEPROM.read(currentAddr);
      ip[charCount] = b;
      currentByte = (int) b;
      charCount++;
      currentAddr++;
    }

    lightIPs[i] = ip;

  }
}


void saveCurrentIpList(){

  EEPROM.write(0, (unsigned byte) 107);
  EEPROM.write(1, (unsigned byte) 108);
  EEPROM.write(2, (unsigned byte) 99);
  EEPROM.write(3, (unsigned byte) 115);

  byte lightCountByte = (byte) lightCount;
  EEPROM.write(4, lightCountByte);

  int currentAddr = 5;
  for(int i = 0; i < lightCount; i++){
    
    unsigned char currentChar = 46;
    int j = 0;
    while((currentChar >= 48 && currentChar <= 57) || currentChar == 46){
      currentChar = lightIPs[i][j];
      EEPROM.write(currentAddr, currentChar);
      currentAddr++;
      j++;
    }

  }

  EEPROM.commit();

}


// -------------------------------------- EEPROM Command Functions ----------------------------------------
bool loadLightCommandsFromEEPROM(){


    //check stored data signature
    if(!(EEPROM.read(COMMAND_SAVEDATA_SIGNATURE_LOCATION) == 99 && EEPROM.read(COMMAND_SAVEDATA_SIGNATURE_LOCATION + 1) == 109 && 
    EEPROM.read(COMMAND_SAVEDATA_SIGNATURE_LOCATION + 2) == 100 && EEPROM.read(COMMAND_SAVEDATA_SIGNATURE_LOCATION + 3) == 115)){
      return false;
    }


    //loop for each command stored
    for(int i = 0; i < 3; i++){

      //get if data is stored for this button
      if(EEPROM.read(516 + i) != 1){
        buttonCommandsLengths[i] = 0;
        continue;
      }

      //get command length
      unsigned char* lenBytes = new unsigned char[4];
      for(int j = 0; j < 4; j++){
        lenBytes[j] = EEPROM.read(COMMANDS_LENGTHS_LOCATION + (i * 4) + j);
      }
      int len = (lenBytes[0] << 24) | (lenBytes[1] << 16) | (lenBytes[2] << 8) | lenBytes[3];
      if(len > 1024){
        delete[] lenBytes;
        return false;
      }


      //set global vars
      buttonCommands[i] = new unsigned char[len + 4];
      buttonCommandsLengths[i] = len;

      //transfer data to global variable
      int pos = COMMAND_LOCATIONS[i];
      buttonCommands[i][0] = lenBytes[0];
      buttonCommands[i][1] = lenBytes[1];
      buttonCommands[i][2] = lenBytes[2];
      buttonCommands[i][3] = lenBytes[3];
      for(int k = 4; k < len + 4; k++){
        
        buttonCommands[i][k] = EEPROM.read(pos);
        pos++;

      }

      delete[] lenBytes;

    }

    return true;
}


void writeCommandToEEPROM(int button, unsigned char* data, int length){


  //write command save data signature
  EEPROM.write(512, (unsigned byte) 99);
  EEPROM.write(513, (unsigned byte) 109);
  EEPROM.write(514, (unsigned byte) 100);
  EEPROM.write(515, (unsigned byte) 115);


  //set commandExists to true for this button
  EEPROM.write(516 + button, 1);


  //write length
  unsigned char* lenBytes = getLength(length);
  for(int i = 0; i < 4; i++){
    EEPROM.write(COMMANDS_LENGTHS_LOCATION + (button * 4) + i, lenBytes[i]);
  }

  //write data
  for(int i = 0; i < length; i++){
    EEPROM.write(i + COMMAND_LOCATIONS[button], data[i]);
  }

  EEPROM.commit();
  delete[] lenBytes;

  //data in memory still needs reloaded after this

}


void handleUpdateCommandsMessage(WiFiClient configClient){

  //get and check number of entries
  int entries = configClient.read();
  if(entries > 3 || entries < 1){
    configClient.println("Invalid number of entries. Must be between 1 and 3 inclusive. Entry number recieved: " + String(entries) + ". Succesfully updated 0 entries");
    return;
  }


  int updatedButtons = 0;
  for(int i = 0; i < entries; i++){


    //get button to update and check it
    int button = configClient.read();
    if(button > 2 || button < 0){
      configClient.println("Invalid button number. Must be between 0 and 2 inclusive. Button number recieved: " + String(button) + ". Succesfully updated " + String(updatedButtons) + "/" + String(entries) + " entries");
      break;
    }


    //check isEncoded bit
    bool isEncoded = false;
    if(configClient.read() == 1){
      isEncoded = true;
    }


    //get command length and check it
    unsigned char* lenBytes = new unsigned char[4];
    for(int j = 0; j < 4; j++){
      lenBytes[j] = configClient.read();
    }
    int len = (lenBytes[0] << 24) | (lenBytes[1] << 16) | (lenBytes[2] << 8) | lenBytes[3];
    if(len > 1024 || len < 1){
      configClient.println("Invalid command length. Must be between 1 and 1024 inclusive. Entry command length recieved: " + String(len) + ". Succesfully updated " + String(updatedButtons) + "/" + String(entries) + " entries");
      delete[] lenBytes;
      break;
    }


    //get data
    unsigned char* data = new unsigned char[len];
    for(int i = 0; i < len; i++){
      data[i] = configClient.read();
    }

    if(!isEncoded){
      unsigned char* tempDelete = data;
      data = encode(data, len);
      delete[] tempDelete;
    }

    writeCommandToEEPROM(button, data, len);
    updatedButtons++;
    delete[] data;
    delete[] lenBytes;

  }

  loadLightCommandsFromEEPROM();

  /*
  configClient.println("OK");

  
  for(int i = 0; i < 3; i++){
    for(int j = 0; j < buttonCommandsLengths[i]; j++){
      configClient.print(buttonCommands[i][j]);
      configClient.print(" ");
    }
    configClient.print("\n");
  }
  */

}




// -------------------------------------- Config Reciever Functions -----------------------------------------


bool checkIfValidIp(char* ip, int len){

  //check for minimum ip size of 7 characters
  if(len < 7){
    return false;
  }


  int currentOctetLen = 0;
  int seperatorCount = 0;
  for(int i = 0; i < len; i++){

    currentOctetLen++;


    //check for double .
    if(currentOctetLen == 1 && (int) ip[i] == 46){
      return false;
    }


  //check for unnecissary leading 0s
    if(currentOctetLen == 2 && (int) ip[i - 1] == 48 && (int) ip[i] != 46){
      return false;
    }


    //check if octets are larger than 3 digits
    if(currentOctetLen > 4){
      return false;
    }

    //check if octet exceeds 255
    if(currentOctetLen == 3){
      if((int) ip[i - 2] > 50){
        return false;
      }
      else if ((int) ip[i - 2] == 50){
        if((int) ip[i - 1] > 53){
          return false;
        }
        else if((int) ip[i - 1] == 53 && (int) ip[i] > 53){
          return false;
        }
      }
    }


    //start new octet
    if((int) ip[i] == 46){
      currentOctetLen = 0;
      seperatorCount++;
    }

  } // end loop

  //ensure right number of octets
  if(seperatorCount != 3){
    return false;
  }

  return true;

}


bool getNewIps(WiFiClient configClient){

  unsigned int ipCount = (unsigned int) configClient.read();
  if(ipCount == 0 || ipCount > 15){
    return false;
  }

  char** ips = new char*[ipCount];
  for(int i = 0; i < ipCount; i++){
    
    int currentByte = 46;
    int charCount = 0;
    char* ip = new char[16];
    while(((currentByte >= 48 && currentByte <= 57) || currentByte == 46) && charCount <= 15){
      char b = configClient.read();
      ip[charCount] = b;
      currentByte = (int) b;
      charCount++;
    }
    charCount--; //undo last increase for stop byte
    ip[charCount] = '\0';
    ips[i] = ip;


    //if IP is invalid, destroy all data from this request and return
    if(!checkIfValidIp(ip, charCount)){
      for(int j = 0; j < i; j++){
        delete [] ips[j];
      }
      delete [] ips;
      return false;
    }

  }//end IP loop


  //destroy old IPs and add new ones
  for(int i = 0; i < lightCount; i++){
    delete [] lightIPs[i];
  }
  char** toDelete = lightIPs;
  lightIPs = ips;
  delete [] toDelete;
  lightCount = ipCount;

  saveCurrentIpList();

  return true;

}


// -------------------------------------- Setup Function -----------------------------------------

void setup() {

  //DEBUG
  pinMode(2, OUTPUT);
  digitalWrite(2, LOW);

  //setup local pins
  //RX
  pinMode(1, INPUT_PULLUP); 
  //TX
  pinMode(3, INPUT_PULLUP); 
  //IO0
  pinMode(0, INPUT_PULLUP);

  //start EEPROM
  EEPROM.begin(4096);

  //get save data or set to "config required" mode
  if(checkForSaveData()){
    loadSaveData();
  }
  else{
    lightCount = 0;
  }

  //load commands from EEPROM
  if(!loadLightCommandsFromEEPROM()){
    buttonCommandsLengths[0] = 0;
    buttonCommandsLengths[1] = 0;
    buttonCommandsLengths[2] = 0;
  }

  //configure static ip
  WiFi.config(localIp, gateway, subnet);

  //wifi connect
  WiFi.begin(ssid, password);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
  }

  //setup config reciever
  server.begin();

  //Serial.println("started");

}


// -------------------------------------- Main Loop Function -----------------------------------------

void loop() {


  //get button pressed (lower button number takes precident if multiple are pressed)
  int buttonPressed = -1;
  if(digitalRead(1) == LOW){
    buttonPressed = 0;
  }
  else if(digitalRead(0) == LOW){
    buttonPressed = 1;
  }
  else if(digitalRead(3) == LOW){
    buttonPressed = 2;
  }


  //light communication
  if((buttonPressed == 0 || buttonPressed == 1 || buttonPressed == 2) && lightCount > 0 && buttonCommandsLengths[buttonPressed] > 0){

    

    WiFiClient client;

    //loop through lights and send command
    for(int i = 0; i < lightCount; i++){

      digitalWrite(2, HIGH);
      
      //Serial.print(lightIPs[i]);
      client.connect(lightIPs[i], 9999);
      client.write(buttonCommands[buttonPressed], buttonCommandsLengths[buttonPressed] + 4);
      client.flush();
      client.stop();
    }

    digitalWrite(2, LOW);
  
  }


  //Config communication
  WiFiClient configClient = server.available();
  //if theres a client
    if(configClient){
      configClient.setTimeout(100);
      //if client 
      if(configClient.connected()){


        //get config type 
        int type = (int) configClient.read();
        
        //congigure IPs message
        if(type == LIGHT_IP_CONFIG){
          if(getNewIps(configClient)){
            configClient.print("OK\n");
          }
          else{
            configClient.print("Syntax Error\n");
          }
        }

        //configure commands message
        else if(type == COMMAND_CONFIG){
          handleUpdateCommandsMessage(configClient);
        }
        
        else{
          configClient.println("Invalid Config Type (byte 0)");
        }

        configClient.stop();
      }
    }
  
}









