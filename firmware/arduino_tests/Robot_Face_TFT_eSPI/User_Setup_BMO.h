// TFT_eSPI settings for the robot: 3.5" ILI9488 SPI screen on an ESP32-S3 N16R8.
//
// TFT_eSPI reads its settings from a file INSIDE the library folder, not from the sketch:
//   Documents\Arduino\libraries\TFT_eSPI\User_Setup.h
// Open that file in Notepad, save a copy of it somewhere first, then select everything
// (Ctrl+A), paste THIS whole file over it, and save.
// (Reinstalling TFT_eSPI from the Library Manager brings the original file back.)

#define USER_SETUP_INFO "Robot ESP32-S3 + ILI9488 3.5in"

#define ILI9488_DRIVER  // the chip answered ID 548066 = ILI9488
#define TFT_WIDTH 320
#define TFT_HEIGHT 480

// Wiring (unchanged from the LovyanGFX tests)
#define TFT_MISO -1  // SDO is not used by this test
#define TFT_MOSI 11  // screen SDI (MOSI)
#define TFT_SCLK 12  // screen SCK
#define TFT_CS 47    // screen CS
#define TFT_DC 2     // screen DC/RS
#define TFT_RST 1    // screen RESET

// Needed on the ESP32-S3 with the Arduino ESP32 core 2.0.x: TFT_eSPI's default SPI port
// setting points at register address 0 there and crashes at start-up.
#define USE_HSPI_PORT

// Slow and safe for the first test (the speed the LovyanGFX tests used)
#define SPI_FREQUENCY 1000000
#define SPI_READ_FREQUENCY 1000000

// Fonts used by the test sketch
#define LOAD_GLCD
#define LOAD_FONT2
#define LOAD_FONT4

// The touch chip is not used: hide TFT_eSPI's "TOUCH_CS pin not defined" warning
#define DISABLE_ALL_LIBRARY_WARNINGS
