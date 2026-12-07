// Modified 2026-12-05 for Growatt access hardening; provenance: lib/README.md.
#pragma once
#if defined(ESP8266)
#include <Updater.h>
#include <Esp8266Image.h>
class VerifiedUpdaterClass {
  public:
    using THandlerFunction_Progress = std::function<void(size_t, size_t)>;
    using THandlerFunction_Error = std::function<void(uint8_t)>;
    using THandlerFunction = std::function<void()>;
  
    VerifiedUpdaterClass();
    ~VerifiedUpdaterClass();

    /* Optionally add a cryptographic signature verification hash and method */
    void installSignature(UpdaterHashClass *hash, UpdaterVerifyClass *verify) {  _hash = hash;  _verify = verify; }

    /*
      Call this to check the space needed for the update
      Will return false if there is not enough space
    */
    bool begin(size_t size, int command = U_FLASH, int ledPin = -1, uint8_t ledOn = LOW);

    /*
      Run Updater from asynchronous callbacs
    */
    void runAsync(bool async){ _async = async; }

    /*
      Writes a buffer to the flash and increments the address
      Returns the amount written
    */
    size_t write(uint8_t *data, size_t len);

    /*
      Writes the remaining bytes from the Stream to the flash
      Uses readBytes() and sets UPDATE_ERROR_STREAM on timeout
      Returns the bytes written
      Should be equal to the remaining bytes when called
      Usable for slow streams like Serial
    */
    size_t writeStream(Stream &data, uint16_t streamTimeout = 60000);

    /*
      If all bytes are written
      this call will write the config to eboot
      and return true
      If there is already an update running but is not finished and !evenIfRemaining
      or there is an error
      this will clear everything and return false
      the last error is available through getError()
      evenIfRemaining is helpful when you update without knowing the final size first
    */
    bool end(bool evenIfRemaining = false);
    void abort(){_reset();}


    /*
      Gets the last error description as string
    */
    String getErrorString() const;

    /*
      Prints the last error to an output stream
    */
    void printError(Print &out);

    /*
      sets the expected MD5 for the firmware (hexString)
    */
    bool setMD5(const char * expected_md5);

    /*
      returns the MD5 String of the successfully ended firmware
    */
    String md5String(void){ return _md5.toString(); }

    /*
      populated the result with the md5 bytes of the successfully ended firmware
    */
    void md5(uint8_t * result){ return _md5.getBytes(result); }

    /*
      This callback will be called when Updater is receiving data
    */
    VerifiedUpdaterClass& onProgress(THandlerFunction_Progress fn) {
      _progress_callback = std::move(fn);
      return *this;
    }

    /*
      This callback will be called when Updater ends
    */
    VerifiedUpdaterClass& onError(THandlerFunction_Error fn) {
      _error_callback = std::move(fn);
      return *this;
    }

    /*
      This callback will be called when Updater begins
    */
    VerifiedUpdaterClass& onStart(THandlerFunction fn) {
      _start_callback = std::move(fn);
      return *this;
    }

    /*
      This callback will be called when Updater ends
    */
    VerifiedUpdaterClass& onEnd(THandlerFunction fn) {
      _end_callback = std::move(fn);
      return *this;
    }

    //Helpers
    uint8_t getError(){ return _error; }
    void clearError(){ _error = UPDATE_ERROR_OK; }
    bool hasError(){ return _error != UPDATE_ERROR_OK; }
    bool isRunning(){ return _size > 0; }
    bool isFinished(){ return _currentAddress == (_startAddress + _size); }
    size_t size(){ return _size; }
    size_t progress(){ return _currentAddress - _startAddress; }
    size_t remaining(){ return _size - (_currentAddress - _startAddress); }

    /*
      Template to write from objects that expose
      available() and read(uint8_t*, size_t) methods
      faster than the writeStream method
      writes only what is available
    */
    template<typename T>
    size_t write(T &data){
      size_t written = 0;
      if (hasError() || !isRunning())
        return 0;

      size_t available = data.available();
      while(available) {
        if(_bufferLen + available > remaining()){
          available = remaining() - _bufferLen;
        }
        if(_bufferLen + available > _bufferSize) {
          size_t toBuff = _bufferSize - _bufferLen;
          data.read(_buffer + _bufferLen, toBuff);
          _bufferLen += toBuff;
          if(!_writeBuffer())
            return written;
          written += toBuff;
        } else {
          data.read(_buffer + _bufferLen, available);
          _bufferLen += available;
          written += available;
          if(_bufferLen == remaining()) {
            if(!_writeBuffer()) {
              return written;
            }
          }
        }
        if(remaining() == 0)
          return written;
        delay(1);
        available = data.available();
      }
      return written;
    }

  private:
    void _reset(bool callback = true);
    bool _writeBuffer();

    bool _verifyHeader(uint8_t data);
    bool _verifyEnd();

    void _setError(int error);    

    bool _async = false;
    uint8_t _error = 0;
    uint8_t *_buffer = nullptr;
    size_t _bufferLen = 0; // amount of data written into _buffer
    size_t _bufferSize = 0; // total size of _buffer
    size_t _size = 0;
    uint32_t _startAddress = 0;
    uint32_t _currentAddress = 0;
    uint32_t _command = U_FLASH;

    String _target_md5;
    MD5Builder _md5;

    int _ledPin = -1;
    uint8_t _ledOn;
    uint8_t _imageFlashMode = 0;

    // Optional signed binary verification
    UpdaterHashClass *_hash = nullptr;
    UpdaterVerifyClass *_verify = nullptr;

    // Optional lifetime callback functions
    THandlerFunction_Progress _progress_callback = nullptr;
    THandlerFunction_Error _error_callback = nullptr;
    THandlerFunction _start_callback = nullptr;
    THandlerFunction _end_callback = nullptr;
};

extern VerifiedUpdaterClass VerifiedUpdate;
#endif
