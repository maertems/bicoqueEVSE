
//----------------
//
//
// Functions
//
//
//----------------
// ********************************************
// SPIFFFS storage Functions
// ********************************************


String storageDir(String name)
{
    String output;
    Dir dir = SPIFFS.openDir(name);
    while (dir.next())
    {
      output += dir.fileName();
      output += " - ";
      File f = dir.openFile("r");
      output += f.size();
      output += "\n";
    }

   return output;
}
String storageRead(String fileName)
{
  String dataText;

  File file = SPIFFS.open(fileName, "r");
  if (!file)
  {
    //logger("FS: opening file error");
    //-- debug
  }
  else
  {
    size_t sizeFile = file.size();
    if (sizeFile > 1000 )
    {
       Serial.println("Size of file is too large");
    }
    else
    {
      dataText = file.readString();
    }
  }

  file.close();
  return dataText;
}

void storageDel(String fileName)
{
  SPIFFS.remove(fileName);
}

// Write into a temporary file then swap : a power loss during the write
// must not destroy the previous content.
bool storageWrite(const char *fileName, String dataText)
{
  String tmpName = String(fileName) + ".tmp";

  File file = SPIFFS.open(tmpName, "w");
  if (!file)
  {
    return false;
  }
  size_t written = file.print(dataText);
  file.close();

  if (written != dataText.length())
  {
    // Write failed (FS full ?). Keep the previous file
    SPIFFS.remove(tmpName);
    return false;
  }

  // SPIFFS can not rename over an existing file
  SPIFFS.remove(fileName);
  return SPIFFS.rename(tmpName, fileName);
}

// To call at boot, before reading fileName : finish or cancel a write interrupted by a power loss
void storageRecover(const char *fileName)
{
  String tmpName = String(fileName) + ".tmp";
  if (!SPIFFS.exists(tmpName))
  {
    return;
  }

  if (SPIFFS.exists(fileName))
  {
    // Stopped before the swap : temporary file can be incomplete, keep the previous one
    SPIFFS.remove(tmpName);
  }
  else
  {
    // Stopped between remove and rename : temporary file is complete
    SPIFFS.rename(tmpName, fileName);
  }
}

bool storageAppend(String fileName, String dataText)
{
  File file = SPIFFS.open(fileName, "a");
  file.print(dataText);
  file.close();
  return true;
}

bool storageClear(char *fileName)
{
  SPIFFS.remove(fileName);
  return true;
}

