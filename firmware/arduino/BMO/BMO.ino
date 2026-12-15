// BMO V18 integration test firmware. All modules enabled; hardware validation required.
// Arduino ESP32 core 3.x. Preserve existing NVS; no flash erase.
#include <Arduino.h>
#include <LovyanGFX.hpp>
#include <math.h>
#include <driver/i2s_std.h>
#include <esp_heap_caps.h>
#include <Wire.h>
#include <Adafruit_VL53L0X.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <NimBLEDevice.h>
#include <time.h>
#include <atomic>
#include "LocalConfig.h"
// ---- BMO_Roots.h (embedded) ----
// Public trusted CA roots; no private keys. TLS validation remains enabled.
static const char BMO_ROOTS[] = R"BMOPEM(
-----BEGIN CERTIFICATE-----
MIIFazCCA1OgAwIBAgIRAIIQz7DSQONZRGPgu2OCiwAwDQYJKoZIhvcNAQELBQAw
TzELMAkGA1UEBhMCVVMxKTAnBgNVBAoTIEludGVybmV0IFNlY3VyaXR5IFJlc2Vh
cmNoIEdyb3VwMRUwEwYDVQQDEwxJU1JHIFJvb3QgWDEwHhcNMTUwNjA0MTEwNDM4
WhcNMzUwNjA0MTEwNDM4WjBPMQswCQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJu
ZXQgU2VjdXJpdHkgUmVzZWFyY2ggR3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBY
MTCCAiIwDQYJKoZIhvcNAQEBBQADggIPADCCAgoCggIBAK3oJHP0FDfzm54rVygc
h77ct984kIxuPOZXoHj3dcKi/vVqbvYATyjb3miGbESTtrFj/RQSa78f0uoxmyF+
0TM8ukj13Xnfs7j/EvEhmkvBioZxaUpmZmyPfjxwv60pIgbz5MDmgK7iS4+3mX6U
A5/TR5d8mUgjU+g4rk8Kb4Mu0UlXjIB0ttov0DiNewNwIRt18jA8+o+u3dpjq+sW
T8KOEUt+zwvo/7V3LvSye0rgTBIlDHCNAymg4VMk7BPZ7hm/ELNKjD+Jo2FR3qyH
B5T0Y3HsLuJvW5iB4YlcNHlsdu87kGJ55tukmi8mxdAQ4Q7e2RCOFvu396j3x+UC
B5iPNgiV5+I3lg02dZ77DnKxHZu8A/lJBdiB3QW0KtZB6awBdpUKD9jf1b0SHzUv
KBds0pjBqAlkd25HN7rOrFleaJ1/ctaJxQZBKT5ZPt0m9STJEadao0xAH0ahmbWn
OlFuhjuefXKnEgV4We0+UXgVCwOPjdAvBbI+e0ocS3MFEvzG6uBQE3xDk3SzynTn
jh8BCNAw1FtxNrQHusEwMFxIt4I7mKZ9YIqioymCzLq9gwQbooMDQaHWBfEbwrbw
qHyGO0aoSCqI3Haadr8faqU9GY/rOPNk3sgrDQoo//fb4hVC1CLQJ13hef4Y53CI
rU7m2Ys6xt0nUW7/vGT1M0NPAgMBAAGjQjBAMA4GA1UdDwEB/wQEAwIBBjAPBgNV
HRMBAf8EBTADAQH/MB0GA1UdDgQWBBR5tFnme7bl5AFzgAiIyBpY9umbbjANBgkq
hkiG9w0BAQsFAAOCAgEAVR9YqbyyqFDQDLHYGmkgJykIrGF1XIpu+ILlaS/V9lZL
ubhzEFnTIZd+50xx+7LSYK05qAvqFyFWhfFQDlnrzuBZ6brJFe+GnY+EgPbk6ZGQ
3BebYhtF8GaV0nxvwuo77x/Py9auJ/GpsMiu/X1+mvoiBOv/2X/qkSsisRcOj/KK
NFtY2PwByVS5uCbMiogziUwthDyC3+6WVwW6LLv3xLfHTjuCvjHIInNzktHCgKQ5
ORAzI4JMPJ+GslWYHb4phowim57iaztXOoJwTdwJx4nLCgdNbOhdjsnvzqvHu7Ur
TkXWStAmzOVyyghqpZXjFaH3pO3JLF+l+/+sKAIuvtd7u+Nxe5AW0wdeRlN8NwdC
jNPElpzVmbUq4JUagEiuTDkHzsxHpFKVK7q4+63SM1N95R1NbdWhscdCb+ZAJzVc
oyi3B43njTOQ5yOf+1CceWxG1bQVs5ZufpsMljq4Ui0/1lvh+wjChP4kqKOJ2qxq
4RgqsahDYVvTH9w7jXbyLeiNdd8XM2w9U/t7y0Ff/9yi0GE44Za4rF2LN9d11TPA
mRGunUHBcnWEvgJBQl9nJEiU0Zsnvgc/ubhPgXRR4Xq37Z0j4r7g1SgEEzwxA57d
emyPxgcYxn/eR44/KJ4EBs+lVDR3veyJm+kXQ99b21/+jh5Xos1AnX5iItreGCc=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICGzCCAaGgAwIBAgIQQdKd0XLq7qeAwSxs6S+HUjAKBggqhkjOPQQDAzBPMQsw
CQYDVQQGEwJVUzEpMCcGA1UEChMgSW50ZXJuZXQgU2VjdXJpdHkgUmVzZWFyY2gg
R3JvdXAxFTATBgNVBAMTDElTUkcgUm9vdCBYMjAeFw0yMDA5MDQwMDAwMDBaFw00
MDA5MTcxNjAwMDBaME8xCzAJBgNVBAYTAlVTMSkwJwYDVQQKEyBJbnRlcm5ldCBT
ZWN1cml0eSBSZXNlYXJjaCBHcm91cDEVMBMGA1UEAxMMSVNSRyBSb290IFgyMHYw
EAYHKoZIzj0CAQYFK4EEACIDYgAEzZvVn4CDCuwJSvMWSj5cz3es3mcFDR0HttwW
+1qLFNvicWDEukWVEYmO6gbf9yoWHKS5xcUy4APgHoIYOIvXRdgKam7mAHf7AlF9
ItgKbppbd9/w+kHsOdx1ymgHDB/qo0IwQDAOBgNVHQ8BAf8EBAMCAQYwDwYDVR0T
AQH/BAUwAwEB/zAdBgNVHQ4EFgQUfEKWrt5LSDv6kviejM9ti6lyN5UwCgYIKoZI
zj0EAwMDaAAwZQIwe3lORlCEwkSHRhtFcP9Ymd70/aTSVaYgLXTWNLxBo1BfASdW
tL4ndQavEi51mI38AjEAi/V3bNTIZargCyzuFJ0nN6T5U6VR5CmD1/iQMVtCnwr1
/q4AaOeMSQ+2b1tbFfLn
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlk28xsBNJiGuiFzANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjEwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjEwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQC2EQKLHuOhd5s73L+UPreVp0A8of2C+X0yBoJx9vaMf/vo
27xqLpeXo4xL+Sv2sfnOhB2x+cWX3u+58qPpvBKJXqeqUqv4IyfLpLGcY9vXmX7w
Cl7raKb0xlpHDU0QM+NOsROjyBhsS+z8CZDfnWQpJSMHobTSPS5g4M/SCYe7zUjw
TcLCeoiKu7rPWRnWr4+wB7CeMfGCwcDfLqZtbBkOtdh+JhpFAz2weaSUKK0Pfybl
qAj+lug8aJRT7oM6iCsVlgmy4HqMLnXWnOunVmSPlk9orj2XwoSPwLxAwAtcvfaH
szVsrBhQf4TgTM2S0yDpM7xSma8ytSmzJSq0SPly4cpk9+aCEI3oncKKiPo4Zor8
Y/kB+Xj9e1x3+naH+uzfsQ55lVe0vSbv1gHR6xYKu44LtcXFilWr06zqkUspzBmk
MiVOKvFlRNACzqrOSbTqn3yDsEB750Orp2yjj32JgfpMpf/VjsPOS+C12LOORc92
wO1AK/1TD7Cn1TsNsYqiA94xrcx36m97PtbfkSIS5r762DL8EGMUUXLeXdYWk70p
aDPvOmbsB4om3xPXV2V4J95eSRQAogB/mqghtqmxlbCluQ0WEdrHbEg8QOB+DVrN
VjzRlwW5y0vtOUucxD/SVRNuJLDWcfr0wbrM7Rv1/oFB2ACYPTrIrnqYNxgFlQID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQU5K8rJnEaK0gnhS9SZizv8IkTcT4wDQYJKoZIhvcNAQEMBQADggIBAJ+qQibb
C5u+/x6Wki4+omVKapi6Ist9wTrYggoGxval3sBOh2Z5ofmmWJyq+bXmYOfg6LEe
QkEzCzc9zolwFcq1JKjPa7XSQCGYzyI0zzvFIoTgxQ6KfF2I5DUkzps+GlQebtuy
h6f88/qBVRRiClmpIgUxPoLW7ttXNLwzldMXG+gnoot7TiYaelpkttGsN/H9oPM4
7HLwEXWdyzRSjeZ2axfG34arJ45JK3VmgRAhpuo+9K4l/3wV3s6MJT/KYnAK9y8J
ZgfIPxz88NtFMN9iiMG1D53Dn0reWVlHxYciNuaCp+0KueIHoI17eko8cdLiA6Ef
MgfdG+RCzgwARWGAtQsgWSl4vflVy2PFPEz0tv/bal8xa5meLMFrUKTX5hgUvYU/
Z6tGn6D/Qqc6f1zLXbBwHSs09dR2CQzreExZBfMzQsNhFRAbd03OIozUhfJFfbdT
6u9AWpQKXCBfTkBdYiJ23//OYb2MI3jSNwLgjt7RETeJ9r/tSQdirpLsQBqvFAnZ
0E6yove+7u7Y/9waLd64NnHi/Hm3lCXRSHNboTXns5lndcEZOitHTtNCjv0xyBZm
2tIMPNuzjsmhDYAPexZ3FL//2wmUspO8IFgV6dtxQ/PeEMMA3KgqlbbC1j+Qa3bb
bP6MvPJwNQzcmRk13NfIRmPVNnGuV/u3gm3c
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFVzCCAz+gAwIBAgINAgPlrsWNBCUaqxElqjANBgkqhkiG9w0BAQwFADBHMQsw
CQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEU
MBIGA1UEAxMLR1RTIFJvb3QgUjIwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAw
MDAwWjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZp
Y2VzIExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjIwggIiMA0GCSqGSIb3DQEBAQUA
A4ICDwAwggIKAoICAQDO3v2m++zsFDQ8BwZabFn3GTXd98GdVarTzTukk3LvCvpt
nfbwhYBboUhSnznFt+4orO/LdmgUud+tAWyZH8QiHZ/+cnfgLFuv5AS/T3KgGjSY
6Dlo7JUle3ah5mm5hRm9iYz+re026nO8/4Piy33B0s5Ks40FnotJk9/BW9BuXvAu
MC6C/Pq8tBcKSOWIm8Wba96wyrQD8Nr0kLhlZPdcTK3ofmZemde4wj7I0BOdre7k
RXuJVfeKH2JShBKzwkCX44ofR5GmdFrS+LFjKBC4swm4VndAoiaYecb+3yXuPuWg
f9RhD1FLPD+M2uFwdNjCaKH5wQzpoeJ/u1U8dgbuak7MkogwTZq9TwtImoS1mKPV
+3PBV2HdKFZ1E66HjucMUQkQdYhMvI35ezzUIkgfKtzra7tEscszcTJGr61K8Yzo
dDqs5xoic4DSMPclQsciOzsSrZYuxsN2B6ogtzVJV+mSSeh2FnIxZyuWfoqjx5RW
Ir9qS34BIbIjMt/kmkRtWVtd9QCgHJvGeJeNkP+byKq0rxFROV7Z+2et1VsRnTKa
G73VululycslaVNVJ1zgyjbLiGH7HrfQy+4W+9OmTN6SpdTi3/UGVN4unUu0kzCq
gc7dGtxRcw1PcOnlthYhGXmy5okLdWTK1au8CcEYof/UVKGFPP0UJAOyh9OktwID
AQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNVHQ4E
FgQUu//KjiOfT5nK2+JopqUVJxce2Q4wDQYJKoZIhvcNAQEMBQADggIBAB/Kzt3H
vqGf2SdMC9wXmBFqiN495nFWcrKeGk6c1SuYJF2ba3uwM4IJvd8lRuqYnrYb/oM8
0mJhwQTtzuDFycgTE1XnqGOtjHsB/ncw4c5omwX4Eu55MaBBRTUoCnGkJE+M3DyC
B19m3H0Q/gxhswWV7uGugQ+o+MePTagjAiZrHYNSVc61LwDKgEDg4XSsYPWHgJ2u
NmSRXbBoGOqKYcl3qJfEycel/FVL8/B/uWU9J2jQzGv6U53hkRrJXRqWbTKH7QMg
yALOWr7Z6v2yTcQvG99fevX4i8buMTolUVVnjWQye+mew4K6Ki3pHrTgSAai/Gev
HyICc/sgCq+dVEuhzf9gR7A/Xe8bVr2XIZYtCtFenTgCR2y59PYjJbigapordwj6
xLEokCZYCDzifqrXPW+6MYgKBesntaFJ7qBFVHvmJ2WZICGoo7z7GJa7Um8M7YNR
TOlZ4iBgxcJlkoKM8xAfDoqXvneCbT+PHV28SSe9zE8P4c52hgQjxcCMElv924Sg
JPFI/2R80L5cFtHvma3AH/vLrrw4IgYmZNralw4/KBVEqE8AyvCazM90arQ+POuV
7LXTWtiBmelDGDfrs7vRWGJB82bSj6p4lVQgw1oudCvV0b4YacCs1aTPObpRhANl
6WLAYv7YTVWW4tAR+kg0Eeye7QUd5MjWHYbL
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDjjCCAnagAwIBAgIQAzrx5qcRqaC7KGSxHQn65TANBgkqhkiG9w0BAQsFADBh
MQswCQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3
d3cuZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBH
MjAeFw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVT
MRUwEwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5j
b20xIDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEcyMIIBIjANBgkqhkiG
9w0BAQEFAAOCAQ8AMIIBCgKCAQEAuzfNNNx7a8myaJCtSnX/RrohCgiN9RlUyfuI
2/Ou8jqJkTx65qsGGmvPrC3oXgkkRLpimn7Wo6h+4FR1IAWsULecYxpsMNzaHxmx
1x7e/dfgy5SDN67sH0NO3Xss0r0upS/kqbitOtSZpLYl6ZtrAGCSYP9PIUkY92eQ
q2EGnI/yuum06ZIya7XzV+hdG82MHauVBJVJ8zUtluNJbd134/tJS7SsVQepj5Wz
tCO7TG1F8PapspUwtP1MVYwnSlcUfIKdzXOS0xZKBgyMUNGPHgm+F6HmIcr9g+UQ
vIOlCsRnKPZzFBQ9RnbDhxSJITRNrw9FDKZJobq7nMWxM4MphQIDAQABo0IwQDAP
BgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAdBgNVHQ4EFgQUTiJUIBiV
5uNu5g/6+rkS7QYXjzkwDQYJKoZIhvcNAQELBQADggEBAGBnKJRvDkhj6zHd6mcY
1Yl9PMWLSn/pvtsrF9+wX3N3KjITOYFnQoQj8kVnNeyIv/iPsGEMNKSuIEyExtv4
NeF22d+mQrvHRAiGfzZ0JFrabA0UWTW98kndth/Jsw1HKj2ZL7tcu7XUIOGZX1NG
Fdtom/DzMNU+MeKNhJ7jitralj41E6Vf8PlwUHBHQRFXGU7Aj64GxJUTFy8bJZ91
8rGOmaFvE7FBcf6IKshPECBV1/MUReXgRPTqh5Uykw7+U0b6LJ3/iyK5S9kJRaTe
pLiaWN0bfVKfjllDiIGknibVb63dDcY3fe0Dkhvld1927jyNxF1WW6LZZm6zNTfl
MrY=
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIDXzCCAkegAwIBAgILBAAAAAABIVhTCKIwDQYJKoZIhvcNAQELBQAwTDEgMB4G
A1UECxMXR2xvYmFsU2lnbiBSb290IENBIC0gUjMxEzARBgNVBAoTCkdsb2JhbFNp
Z24xEzARBgNVBAMTCkdsb2JhbFNpZ24wHhcNMDkwMzE4MTAwMDAwWhcNMjkwMzE4
MTAwMDAwWjBMMSAwHgYDVQQLExdHbG9iYWxTaWduIFJvb3QgQ0EgLSBSMzETMBEG
A1UEChMKR2xvYmFsU2lnbjETMBEGA1UEAxMKR2xvYmFsU2lnbjCCASIwDQYJKoZI
hvcNAQEBBQADggEPADCCAQoCggEBAMwldpB5BngiFvXAg7aEyiie/QV2EcWtiHL8
RgJDx7KKnQRfJMsuS+FggkbhUqsMgUdwbN1k0ev1LKMPgj0MK66X17YUhhB5uzsT
gHeMCOFJ0mpiLx9e+pZo34knlTifBtc+ycsmWQ1z3rDI6SYOgxXG71uL0gRgykmm
KPZpO/bLyCiR5Z2KYVc3rHQU3HTgOu5yLy6c+9C7v/U9AOEGM+iCK65TpjoWc4zd
QQ4gOsC0p6Hpsk+QLjJg6VfLuQSSaGjlOCZgdbKfd/+RFO+uIEn8rUAVSNECMWEZ
XriX7613t2Saer9fwRPvm2L7DWzgVGkWqQPabumDk3F2xmmFghcCAwEAAaNCMEAw
DgYDVR0PAQH/BAQDAgEGMA8GA1UdEwEB/wQFMAMBAf8wHQYDVR0OBBYEFI/wS3+o
LkUkrk1Q+mOai97i3Ru8MA0GCSqGSIb3DQEBCwUAA4IBAQBLQNvAUKr+yAzv95ZU
RUm7lgAJQayzE4aGKAczymvmdLm6AC2upArT9fHxD4q/c2dKg8dEe3jgr25sbwMp
jjM5RcOO5LlXbKr8EpbsU8Yt5CRsuZRj+9xTaGdWPoO4zzUhw8lo/s7awlOqzJCK
6fBdRoyV3XpYKBovHd7NADdBj+1EbddTKJd+82cEHhXXipa0095MJ6RMG3NzdvQX
mcIfeg7jLQitChws/zyrVQ4PkX4268NXSb7hLi18YIvDQVETI53O9zJrlAGomecs
Mx86OyXShkDOOyyGeMlhLxS67ttVb9+E7gUJTb0o2HLO02JQZR7rkpeDMdmztcpH
WD9f
-----END CERTIFICATE-----
)BMOPEM";
// ---- end embedded BMO_Roots.h ----

// ---------------- settings (all proven on the hardware) ----------------
#define SPI_MHZ 1          // raise only after testing a higher speed
#define ROTATION 3         // 3 = upright on this screen
#define SWAP_RB 0          // 1 = red and blue swapped
#define STRIP_ROWS 10      // the face is sent in strips of 10 rows
#define START_WAIT_MS 150  // datasheet minimum before Sleep Out is 120 ms after RESET

const int kOffPins[] = {39, 40, 41, 42, 18};  // motor driver IN1-IN4 and amplifier enable

// ---------------- ILI9488 with the datasheet's start-up timing ----------------
// LovyanGFX's init() runs getInitCommands(0), (1), (2)... until one returns nullptr.
// List 0 only waits, list 1 is LovyanGFX's own ILI9488 list (unchanged), list 2 wakes again.
class Panel_ILI9488_Timed : public lgfx::Panel_ILI9488 {
 protected:
  const uint8_t* getInitCommands(uint8_t listno) const override {
    static constexpr uint8_t waitFirst[] = {
        CMD_NOP, 0 + CMD_INIT_DELAY, START_WAIT_MS,  // do nothing, then wait 150 ms
        0xFF, 0xFF};
    static constexpr uint8_t wakeAgain[] = {
        CMD_SLPOUT, 0 + CMD_INIT_DELAY, 150,  // Sleep Out again (no effect if already awake)
        CMD_DISPON, 0 + CMD_INIT_DELAY, 50,   // Display On again
        0xFF, 0xFF};
    switch (listno) {
      case 0: return waitFirst;
      case 1: return lgfx::Panel_ILI9488::getInitCommands(0);
      case 2: return wakeAgain;
      default: return nullptr;
    }
  }
};

class LGFX : public lgfx::LGFX_Device {
  Panel_ILI9488_Timed _panel;
  lgfx::Bus_SPI _bus;

 public:
  LGFX() {
    {
      auto b = _bus.config();
      b.spi_host = SPI2_HOST;
      b.spi_mode = 0;
      b.freq_write = SPI_MHZ * 1000000;
      b.freq_read = SPI_MHZ * 1000000;
      b.spi_3wire = false;
      b.use_lock = true;
      b.dma_channel = 0;  // DMA off (proven)
      b.pin_sclk = 12;    // SCK
      b.pin_mosi = 11;    // SDI / MOSI
      b.pin_miso = -1;    // not used
      b.pin_dc = 2;       // DC / RS
      _bus.config(b);
      _panel.setBus(&_bus);
    }
    {
      auto c = _panel.config();
      c.pin_cs = 47;
      c.pin_rst = 1;
      c.pin_busy = -1;
      c.panel_width = 320;
      c.panel_height = 480;
      c.memory_width = 320;
      c.memory_height = 480;
      c.readable = false;
      c.invert = false;
      c.rgb_order = false;
      c.dlen_16bit = false;
      c.bus_shared = false;
      _panel.config(c);
    }
    setPanel(&_panel);
  }
};

LGFX tft;

// ===== face renderer (plain C++, no Arduino calls) =====
// Draws the face into one row of 480 RGB pixels (3 bytes each). Shapes are signed distance
// fields, so every edge is anti-aliased (smooth, not pixelated).

const int kW = 480, kH = 320;

struct Rgb {
  float r, g, b;
};

// Colours (0..255). Change them here to restyle the face.
const Rgb kBgTop = {152, 234, 198};     // mint green at the top
const Rgb kBgBottom = {92, 204, 158};   // deeper green at the bottom
const Rgb kInk = {22, 32, 40};          // eyes and mouth (near black)
const Rgb kShine = {255, 255, 255};     // eye highlights
const Rgb kCheek = {255, 118, 146};     // cheeks

// Layout (pixels, landscape 480 x 320).
const float kEyeDX = 92, kEyeY = 128;           // eyes: centre +-92 px, 128 px from the top
const float kEyeHalfW = 32, kEyeHalfH = 48;     // eye size 64 x 96, fully rounded ends
const float kShineR = 12, kShineSmallR = 6;     // highlight radii
const float kCheekDX = 150, kCheekY = 204, kCheekRX = 34, kCheekRY = 18, kCheekAlpha = 0.72f;
const float kMouthCY = 176, kMouthR = 66, kMouthHalfAngle = 0.96f, kMouthThick = 14;  // ~55 degrees

static inline float clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }
static inline float edge(float d) { return clampf(0.5f - d, 0.f, 1.f); }  // 1-pixel anti-aliasing
static inline float softEdge(float d, float feather) { return clampf(0.5f - d / feather, 0.f, 1.f); }
static inline void mix(Rgb& c, const Rgb& s, float a) {
  c.r += (s.r - c.r) * a, c.g += (s.g - c.g) * a, c.b += (s.b - c.b) * a;
}

static float sdRoundRect(float px, float py, float cx, float cy, float hw, float hh, float r) {
  float qx = fabsf(px - cx) - (hw - r), qy = fabsf(py - cy) - (hh - r);
  float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
  float inside = fminf(fmaxf(qx, qy), 0.f);
  return sqrtf(ox * ox + oy * oy) + inside - r;
}

static float sdCircle(float px, float py, float cx, float cy, float r) {
  float dx = px - cx, dy = py - cy;
  return sqrtf(dx * dx + dy * dy) - r;
}

static float sdEllipse(float px, float py, float cx, float cy, float rx, float ry) {  // approximate
  float dx = (px - cx) / rx, dy = (py - cy) / ry;
  return (sqrtf(dx * dx + dy * dy) - 1.f) * fminf(rx, ry);
}

// Smile: a thick arc below (cx, cy), opening upwards, with round ends.
static float sdSmile(float px, float py, float cx, float cy, float R, float halfAngle, float thick) {
  float vx = px - cx, vy = py - cy, len = sqrtf(vx * vx + vy * vy);
  float s = sinf(halfAngle), c = cosf(halfAngle);
  if (vy > 0 && vy >= len * c) return fabsf(len - R) - thick * 0.5f;  // inside the arc's angle
  float ex = fabsf(vx) - R * s, ey = vy - R * c;                     // nearest round end
  return sqrtf(ex * ex + ey * ey) - thick * 0.5f;
}

Rgb facePixel(float x, float y) {
  // background: vertical gradient + soft darkening towards the corners
  float t = y / (kH - 1);
  Rgb c = {kBgTop.r + (kBgBottom.r - kBgTop.r) * t, kBgTop.g + (kBgBottom.g - kBgTop.g) * t,
           kBgTop.b + (kBgBottom.b - kBgTop.b) * t};
  float nx = (x - kW * 0.5f) / (kW * 0.5f), ny = (y - kH * 0.5f) / (kH * 0.5f);
  float shade = 1.f - 0.07f * (nx * nx + ny * ny);
  c.r *= shade, c.g *= shade, c.b *= shade;

  const float mx = kW * 0.5f;
  // cheeks (soft)
  if (y > kCheekY - kCheekRY - 8 && y < kCheekY + kCheekRY + 8) {
    for (int side = -1; side <= 1; side += 2) {
      float cx = mx + side * kCheekDX;
      if (fabsf(x - cx) < kCheekRX + 8) mix(c, kCheek, kCheekAlpha * softEdge(sdEllipse(x, y, cx, kCheekY, kCheekRX, kCheekRY), 8.f));
    }
  }
  // eyes + highlights
  if (y > kEyeY - kEyeHalfH - 2 && y < kEyeY + kEyeHalfH + 2) {
    for (int side = -1; side <= 1; side += 2) {
      float ex = mx + side * kEyeDX;
      if (fabsf(x - ex) > kEyeHalfW + 2) continue;
      mix(c, kInk, edge(sdRoundRect(x, y, ex, kEyeY, kEyeHalfW, kEyeHalfH, kEyeHalfW)));
      mix(c, kShine, edge(sdCircle(x, y, ex + 11, kEyeY - 24, kShineR)));
      mix(c, kShine, 0.9f * edge(sdCircle(x, y, ex - 12, kEyeY + 22, kShineSmallR)));
    }
  }
  // smile
  if (y > kMouthCY && y < kMouthCY + kMouthR + kMouthThick && fabsf(x - mx) < kMouthR + kMouthThick)
    mix(c, kInk, edge(sdSmile(x, y, mx, kMouthCY, kMouthR, kMouthHalfAngle, kMouthThick)));
  return c;
}

// Fills one screen row (row index as sent to the panel) with 480 pixels of 3 bytes each.
// turn180 / mirror flip the picture in software, so it works the same on any panel chip.
void renderFaceRow(int row, uint8_t* out, bool turn180, bool mirror) {
  for (int col = 0; col < kW; col++) {
    int x = col, y = row;
    if (turn180) x = kW - 1 - x, y = kH - 1 - y;
    if (mirror) x = kW - 1 - x;
    Rgb c = facePixel(x + 0.5f, y + 0.5f);
    out[col * 3 + 0] = (uint8_t)clampf(c.r + 0.5f, 0.f, 255.f);
    out[col * 3 + 1] = (uint8_t)clampf(c.g + 0.5f, 0.f, 255.f);
    out[col * 3 + 2] = (uint8_t)clampf(c.b + 0.5f, 0.f, 255.f);
  }
}
// ===== end of face renderer =====

// Sends the face in strips of STRIP_ROWS rows, 24-bit colour (the panel keeps 18 bits).
void drawFaceStrip(int y0) {
  static uint8_t raw[kW * 3];
  static lgfx::rgb888_t strip[kW * STRIP_ROWS];
    for (int r = 0; r < STRIP_ROWS; r++) {
      renderFaceRow(y0 + r, raw, false, false);
      for (int i = 0; i < kW; i++) {
        uint8_t R = raw[i * 3], G = raw[i * 3 + 1], B = raw[i * 3 + 2];
        strip[r * kW + i] = SWAP_RB ? lgfx::rgb888_t(B, G, R) : lgfx::rgb888_t(R, G, B);
      }
    }
    tft.pushImage(0, y0, kW, STRIP_ROWS, strip);
}

void drawFace() {
  for (int y0=0; y0<kH; y0+=STRIP_ROWS) drawFaceStrip(y0);
}

// ===== Dual motor test: Arduino ESP32 Core 3.x =====
const int motorPins[] = {39, 40, 41, 42};
const bool reverseA = false;
bool reverseB = true;  // mirrored wheel mounting; FLIP B toggles this
const uint32_t RAMP = 3000, HOLD = 1500, PAUSE = 1500;
const uint32_t LIMIT = 60000;
bool pwmReady = false, screenReady = false, running = false;
bool demoActive = false;
bool demoListenPending = false;
// Front sensor only. Invalid/out-of-range results are NOT considered clear.
const uint16_t RANGE_STOP_MM = 200, RANGE_RELEASE_MM = 220;
const uint32_t RANGE_STALE_MS = 250;
Adafruit_VL53L0X rangeSensor;
bool rangeReady = false, rangeValid = false, rangeBlocked = true;
bool rangeStream = false, rangePaused = false, discardRange = false;
uint16_t rangeMM = 0;
uint8_t rangeStatus = 255;
uint32_t rangeAt = 0, rangePollAt = 0, rangeLogAt = 0;
bool startMic(bool echo);
bool rangeClear() {
  return rangeReady && rangeValid && !rangeBlocked && millis() - rangeAt <= RANGE_STALE_MS;
}
const uint32_t DEMO_RAMP = 3000, DEMO_HOLD = 2000;
int selected = 3, phase = 0, maxDuty = 255, currentDuty = 0;
int refreshRow = -1;
uint32_t started = 0, phaseAt = 0, lastLog = 0;
String input;

static std::atomic<uint32_t> motorRequest{0};
void allOff() {
  motorRequest.store(0);
  currentDuty = 0;
}
void stopTest() {
  running = false;
  allOff();
  Serial.println("STOPPED");
}
void rangeReport() {
  if (!rangeReady) Serial.println("DISTANCE NOT READY: check SDA 8, SCL 9, 3.3V, GND");
  else if (!rangeValid || millis() - rangeAt > RANGE_STALE_MS)
    Serial.printf("DISTANCE INVALID/STALE | status=%u | motors locked\n", (unsigned)rangeStatus);
  else Serial.printf("DISTANCE %u mm (%.1f cm) | %s\n", (unsigned)rangeMM,
                     rangeMM / 10.0, rangeBlocked ? "BLOCKED" : "CLEAR");
}
bool initRange() {
  if (!Wire.begin(8, 9, 100000)) return false;
  Wire.setTimeOut(25);
  if (!rangeSensor.begin(0x29, false, &Wire)) return false;
  return rangeSensor.startRangeContinuous(60);
}
void updateRange() {
  if (!rangeReady) return;
  uint32_t now = millis();
  if (now - rangePollAt >= 10) {
    rangePollAt = now;
    if (rangeSensor.isRangeComplete()) {
      uint16_t mm = 0xffff;
      if (rangeSensor.Status == VL53L0X_ERROR_NONE) mm = rangeSensor.readRangeResult();
      rangeStatus = rangeSensor.Status == VL53L0X_ERROR_NONE ? rangeSensor.readRangeStatus() : 255;
      rangeAt = millis();
      rangeMM = mm;
      rangeValid = !discardRange && rangeStatus == 0 && mm > 0 && mm != 0xffff;
      discardRange = false;
      if (!rangeValid || mm <= RANGE_STOP_MM) rangeBlocked = true;
      else if (mm >= RANGE_RELEASE_MM) rangeBlocked = false;
    }
  }
  if (millis() - rangeAt > RANGE_STALE_MS) { rangeValid = false; rangeBlocked = true; }
  if (running && !rangeClear()) {
    demoActive = false; demoListenPending = false;
    stopTest();
    Serial.println("SAFETY STOP: obstacle or invalid distance. Send START/DEMO again when clear.");
    rangeReport();
  }
  if (rangeStream && millis() - rangeLogAt >= 300) { rangeLogAt = millis(); rangeReport(); }
}
void drivePair(int p, int q, int duty, bool reverse) {
  if (reverse) {
    ledcWrite(p, 0);
    ledcWrite(q, duty);
  } else {
    ledcWrite(q, 0);
    ledcWrite(p, duty);
  }
}
// ===== Offline speech test: MAX98357A, ESP32 Core 3.x =====
// Embedded synthetic speech: "Be a good boy for mommy."
// 16 kHz signed 8-bit mono; converted to 16-bit stereo for I2S.
const int AMP_SD = 18;
const uint32_t AUDIO_RATE = 16000;
const size_t LEAD = 3200, TAIL = 3200, AUDIO_CHUNK = 128;
const size_t AMP_ENABLE_AFTER = 2048;
static const int8_t speechPCM[] = {
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,2,2,3,3,4,5,6,6,7,
  8,9,8,0,5,13,14,14,14,9,5,11,15,15,13,11,12,13,12,12,8,7,6,5,5,4,2,1,0,-2,-4,-5,
  -7,-8,-9,-10,-11,-13,-12,-14,-15,-14,-13,-14,-13,-11,-9,-10,-12,-15,-17,-16,-10,-4,-4,-7,-9,-7,-7,-5,-5,-6,-5,-4,
  -2,-1,-2,-3,-2,1,0,0,-1,-1,-1,3,4,3,4,6,5,4,5,5,4,7,14,17,12,8,5,7,17,24,21,14,
  14,19,17,16,18,17,16,18,20,19,9,6,14,20,15,10,2,-14,-10,9,13,-1,-9,-12,-19,-19,-8,-7,-14,-15,-16,-18,
  -20,-22,-19,-15,-16,-16,-15,-18,-17,-8,-3,-9,-15,-15,-13,-8,-3,-2,-5,-5,-4,-2,-2,-4,-2,-1,-3,-2,2,2,1,1,
  2,0,-1,-1,1,4,4,4,7,6,2,4,9,8,12,15,8,4,14,20,17,16,15,10,14,21,21,16,17,22,21,10,
  3,9,14,14,14,7,-10,-10,10,14,-4,-15,-15,-16,-13,-5,-8,-18,-21,-16,-14,-19,-20,-14,-11,-16,-18,-15,-14,-12,-3,-5,
  -15,-15,-6,-2,-4,-5,-5,-4,-1,1,-1,-2,0,2,2,2,-3,-7,-5,2,3,4,3,1,0,0,0,0,2,6,6,1,
  0,10,17,9,5,9,8,10,20,20,11,11,18,19,15,14,18,22,13,3,9,13,16,19,6,-21,-12,18,13,-12,-16,-11,
  -9,-8,-7,-17,-25,-18,-12,-14,-17,-13,-8,-14,-22,-17,-6,-6,-11,-11,-11,-9,0,5,-4,-10,-3,3,0,-2,0,2,-1,-1,
  1,2,0,0,1,-2,-2,2,2,-4,-2,3,2,-3,-2,6,6,0,1,4,7,12,13,4,2,16,21,12,8,16,19,13,
  11,17,21,15,8,7,7,14,21,5,-18,-7,18,8,-16,-18,-9,-6,-8,-12,-17,-18,-15,-13,-14,-16,-12,-10,-17,-18,-5,0,
  -11,-16,-5,1,-2,-3,-3,-3,0,4,2,-2,-1,4,3,-1,-1,3,2,-2,-2,1,1,-1,-3,-2,2,2,-3,-3,1,3,
  4,3,-1,0,11,14,3,0,12,16,10,9,13,13,10,11,15,16,12,9,5,4,13,19,1,-18,-3,18,5,-16,-14,-6,
  -7,-8,-9,-15,-17,-13,-11,-13,-13,-11,-12,-16,-13,-3,-1,-12,-15,-4,3,-2,-6,-3,-1,0,2,1,-2,-1,4,4,-2,-3,
  3,4,-2,-5,0,2,-2,-5,0,3,-2,-4,-1,2,5,8,1,-6,6,23,15,0,4,18,23,17,14,17,19,16,19,23,
  20,15,13,9,6,21,27,-6,-27,3,27,1,-29,-20,-6,-9,-13,-16,-23,-25,-17,-15,-21,-20,-13,-18,-27,-17,0,-4,-22,-21,
  -1,5,-7,-9,-3,-2,1,5,1,-4,1,6,3,-4,0,5,2,-4,-2,2,2,-3,-4,0,3,-1,-4,-1,4,4,5,2,
  -3,7,22,14,-3,6,24,21,11,14,20,17,14,19,22,17,14,13,6,7,25,20,-16,-21,14,22,-11,-26,-12,-6,-11,-14,
  -17,-20,-21,-19,-17,-17,-17,-15,-19,-25,-13,3,-8,-25,-15,4,1,-8,-6,-3,-3,2,4,-1,-3,1,5,1,-3,0,5,0,
  -5,-2,4,-1,-7,-3,5,2,-6,-2,4,3,6,10,1,-4,17,32,12,-3,16,32,26,20,23,23,22,24,29,30,25,18,
  14,8,17,39,17,-33,-20,32,23,-30,-35,-10,-10,-18,-19,-26,-32,-27,-24,-26,-25,-21,-22,-33,-31,-9,1,-23,-34,-8,6,-8,
  -12,-4,-2,-4,2,4,-1,-3,3,4,-1,-2,2,4,-2,-4,1,2,-3,-4,1,2,-2,-3,2,2,2,9,9,-4,0,26,
  27,2,1,25,31,20,18,22,24,22,23,28,26,20,19,13,3,23,38,-1,-39,0,39,2,-39,-21,-4,-15,-20,-18,-25,-31,
  -26,-21,-23,-24,-19,-21,-33,-27,-1,-2,-29,-29,-1,4,-10,-11,-3,-3,-4,2,4,-1,-4,2,4,-3,-1,6,2,-10,-3,7,
  2,-8,-2,4,0,-3,2,6,1,5,19,9,-10,14,47,25,-8,14,46,38,23,28,33,28,31,42,37,22,27,31,8,9,
  50,36,-40,-38,40,38,-37,-48,-9,-10,-31,-26,-24,-38,-43,-33,-29,-32,-28,-25,-41,-48,-16,8,-25,-50,-18,9,-7,-20,-7,-2,
  -8,-3,5,1,-5,0,5,-2,-4,5,6,-4,-5,3,2,-4,-3,4,4,-3,-2,5,5,5,14,10,-6,6,37,30,0,5,
  32,37,24,22,27,25,23,30,35,24,18,24,14,2,29,42,-13,-43,13,43,-12,-45,-16,-2,-19,-23,-20,-27,-32,-26,-23,-26,
  -25,-22,-27,-34,-23,-2,-12,-35,-25,2,-1,-20,-13,0,-6,-8,1,0,-7,-2,4,0,-4,-1,2,0,-3,1,5,-1,-5,6,
  9,0,2,10,4,5,23,21,-4,4,37,39,12,9,29,38,32,30,30,28,26,34,39,28,22,28,17,2,27,46,-4,-44,
  4,44,-4,-46,-21,-2,-21,-27,-19,-30,-40,-29,-24,-30,-32,-27,-33,-38,-25,-9,-19,-40,-30,0,-3,-26,-22,-3,-5,-12,-3,-2,
  -12,-8,6,3,-8,-4,3,0,-1,4,3,-3,-1,8,6,2,5,8,2,7,21,15,-1,6,27,27,12,10,20,26,23,22,
  25,20,15,21,29,21,15,17,9,2,24,30,-10,-31,10,31,-9,-34,-12,0,-14,-17,-15,-23,-25,-17,-16,-22,-22,-20,-22,-23,
  -16,-8,-15,-28,-20,0,-3,-20,-17,-2,-3,-9,-4,-3,-9,-5,4,0,-7,-1,4,-3,-4,8,8,-5,-2,10,8,4,9,7,
  0,12,25,13,-2,10,29,26,11,12,24,27,20,22,27,22,15,22,27,20,19,19,2,1,33,29,-24,-30,24,30,-22,-35,
  -5,1,-17,-19,-17,-24,-23,-16,-18,-24,-22,-19,-23,-24,-13,-7,-22,-32,-12,5,-9,-26,-14,1,-5,-10,-5,-5,-8,-3,3,-3,
  -6,1,2,-3,0,5,2,-2,2,6,3,6,9,2,-1,14,19,4,-2,14,22,12,6,13,17,14,14,18,17,10,11,18,
  16,10,14,10,-4,6,28,8,-27,-8,27,7,-26,-16,4,-4,-13,-11,-12,-17,-12,-8,-13,-17,-14,-12,-14,-14,-7,-8,-17,-17,
  -3,1,-13,-16,-3,1,-7,-7,-3,-4,-4,1,-2,-5,0,3,-2,-5,4,8,-1,-2,6,6,3,9,8,-1,4,19,16,-1,
  2,20,21,8,8,17,16,12,15,20,15,8,12,19,15,12,12,2,-1,20,23,-12,-24,12,25,-10,-28,-6,4,-8,-13,-12,
  -17,-14,-7,-11,-19,-16,-10,-13,-17,-10,-6,-15,-19,-8,0,-8,-18,-10,0,-3,-9,-7,-4,-4,-1,0,-5,-5,3,3,-2,-2,
  4,4,0,1,4,3,4,7,3,0,8,13,5,-1,9,14,8,5,9,11,9,8,10,11,9,5,8,11,9,7,5,-1,
  4,16,5,-15,-5,16,5,-15,-10,1,-3,-8,-7,-10,-13,-8,-5,-11,-15,-11,-7,-11,-14,-8,-6,-12,-15,-6,-2,-10,-13,-7,
  -3,-6,-6,-5,-5,-4,-1,-2,-3,-2,0,-1,0,3,3,0,2,7,9,6,6,6,7,11,13,9,5,9,15,13,7,10,
  15,13,11,13,16,15,12,14,17,15,12,14,12,8,10,15,3,-7,0,6,-5,-14,-10,-8,-13,-16,-14,-14,-16,-15,-12,-10,
  -10,-10,-7,-5,-4,-2,-1,-2,-1,1,1,0,0,0,0,-1,0,0,0,-1,-1,0,0,0,0,0,0,1,0,0,0,1,
  0,0,0,0,0,-1,-1,-1,-1,-2,0,1,0,0,3,5,6,8,10,12,13,16,17,17,16,19,18,13,12,15,7,-3,
  0,3,-6,-16,-14,-13,-19,-21,-18,-18,-21,-19,-15,-13,-11,-8,-6,-5,-1,1,2,2,3,3,3,3,3,2,0,1,1,0,
  -1,-1,0,-1,-1,-1,0,0,0,0,0,0,2,2,0,-1,0,-1,-2,-4,-5,-5,-7,-7,-6,-6,-7,-5,0,3,6,10,
  14,18,24,29,32,32,32,35,34,26,25,28,14,-5,0,6,-13,-31,-26,-25,-36,-40,-34,-34,-36,-32,-25,-20,-15,-9,-4,-1,
  2,9,13,11,9,11,12,8,7,5,3,1,-1,-2,-2,-2,-3,-3,-2,-2,-1,1,1,0,2,4,2,1,3,2,0,-1,
  -2,-4,-6,-7,-10,-11,-11,-11,-11,-10,-5,0,1,2,11,21,23,26,33,34,31,37,38,28,26,29,13,-6,1,5,-15,-31,
  -28,-30,-38,-37,-32,-33,-32,-27,-23,-17,-9,-1,2,2,6,12,14,12,11,11,8,5,4,2,0,-1,-3,-5,-5,-4,-3,-4,
  -3,-2,0,1,2,2,4,6,5,5,6,6,4,2,-1,-2,-3,-6,-14,-15,-12,-15,-18,-12,-5,-6,-7,3,18,25,29,36,
  41,40,43,53,48,38,40,34,3,-10,7,3,-28,-41,-37,-46,-54,-48,-40,-41,-36,-29,-27,-21,-6,7,10,8,11,16,17,12,
  12,12,8,3,-1,-5,-6,-5,-5,-8,-8,-7,-6,-5,-3,-2,-2,2,2,2,5,6,5,6,7,5,5,6,5,1,-3,-8,
  -8,-8,-10,-12,-12,-10,-11,-11,-4,10,20,20,22,28,32,34,44,49,38,33,35,14,-10,-2,11,-8,-31,-33,-36,-49,-48,-37,
  -33,-29,-20,-18,-21,-13,1,12,13,12,13,14,10,5,5,5,2,-3,-4,-8,-10,-9,-7,-6,-6,-5,-4,-3,-2,-2,0,2,
  4,4,4,6,9,8,11,15,12,7,4,2,-2,-2,-1,-9,-17,-17,-16,-20,-18,-5,13,22,18,15,26,39,46,58,67,55,
  44,43,22,-13,-10,16,4,-32,-42,-44,-60,-67,-54,-45,-36,-18,-9,-17,-19,-6,10,15,17,19,20,16,6,-5,-7,-7,-8,-8,
  -11,-14,-15,-11,-9,-10,-8,-3,-1,-2,-2,0,0,0,0,3,7,6,5,10,12,10,9,9,10,10,8,1,-9,-14,-15,-14,
  -15,-10,0,8,11,5,3,19,37,43,52,58,48,34,28,13,-12,-7,13,7,-21,-31,-36,-52,-58,-49,-44,-34,-12,3,-4,-8,
  -4,4,10,12,11,11,15,9,-4,-12,-15,-19,-16,-10,-12,-14,-6,1,-2,-5,-2,1,2,0,-2,-4,-1,2,2,1,-3,-1,
  11,18,15,17,26,27,17,7,-4,-14,-13,-6,-8,-11,-8,-1,3,-5,-12,3,39,62,67,75,73,53,36,26,-1,-23,-2,25,
  5,-25,-35,-47,-70,-77,-69,-62,-45,-7,14,7,-1,3,8,8,6,2,9,14,8,-6,-16,-25,-30,-24,-15,-18,-14,3,10,3,
  -3,4,5,0,1,0,-2,-3,1,0,-4,-6,3,12,14,14,21,23,18,9,1,-8,-10,-6,-2,-5,-8,-5,0,-2,-10,-6,
  17,40,48,53,58,47,32,25,12,-14,-14,11,14,-9,-24,-30,-44,-56,-54,-50,-41,-19,4,9,2,1,4,7,5,2,3,9,
  8,0,-7,-14,-21,-21,-13,-13,-13,-5,6,5,0,2,4,0,-1,2,-1,-5,1,5,-4,-8,3,14,14,14,23,27,21,12,
  5,-6,-13,-6,-2,-6,-10,-6,0,-2,-10,-11,12,41,54,60,64,57,37,28,17,-9,-18,7,19,-4,-25,-31,-45,-62,-62,-57,
  -50,-27,2,11,4,-2,4,8,6,2,2,8,11,4,-9,-16,-24,-23,-17,-13,-15,-7,4,4,-2,0,4,2,0,1,0,-2,
  0,2,-2,-6,2,11,11,11,16,19,15,10,3,-5,-8,-5,-1,-2,-6,-6,-2,-2,-6,-8,7,28,39,44,47,40,28,20,
  14,-5,-13,3,13,-1,-18,-23,-33,-44,-45,-41,-36,-22,-1,8,3,0,1,4,6,3,1,5,8,2,-7,-11,-15,-17,-13,-10,
  -9,-6,1,3,1,0,1,1,0,2,0,-2,-2,2,-1,-4,2,10,13,13,17,19,17,12,3,-6,-8,-5,-2,-3,-7,-6,
  -2,1,-6,-9,9,32,43,46,51,45,31,23,14,-7,-14,5,13,-4,-20,-24,-36,-48,-49,-44,-38,-23,-1,8,4,0,2,6,
  4,2,1,6,6,1,-5,-12,-17,-19,-12,-10,-12,-6,3,3,-1,0,4,1,-2,0,1,-1,0,2,-1,-2,3,8,8,9,
  13,15,12,7,0,-4,-4,-2,-2,-3,-2,-2,-1,-1,-6,-4,11,25,29,32,35,28,16,14,8,-7,-8,5,8,-6,-15,-18,
  -26,-35,-33,-29,-23,-12,1,5,1,-1,1,3,2,0,2,4,3,-2,-5,-8,-12,-13,-8,-6,-7,-2,1,1,0,1,2,-1,
  0,2,0,-2,0,1,-1,0,7,8,8,10,14,13,10,6,0,-4,-3,-1,-2,-1,-3,-2,2,1,-6,0,18,28,30,35,
  34,23,16,12,1,-10,-3,8,2,-13,-16,-20,-31,-36,-32,-27,-20,-7,4,3,-2,-1,2,4,2,0,2,5,2,-3,-7,-10,
  -13,-10,-5,-4,-6,-3,0,0,0,-1,-2,-1,1,1,0,0,2,1,2,5,4,4,7,10,8,6,4,2,-1,-2,-2,-3,
  -3,-1,3,5,2,-2,1,11,16,16,18,22,18,13,10,3,-5,-4,3,2,-7,-13,-14,-19,-23,-19,-15,-13,-10,-3,0,-3,
  -4,-3,1,4,5,3,2,1,0,-3,-4,-4,-5,-4,-3,-2,-3,-4,-2,-2,-1,-1,0,0,0,1,2,2,4,5,4,3,
  4,5,4,4,4,3,1,0,-1,-4,-6,-3,1,4,5,5,4,7,12,12,12,18,21,16,11,6,-2,-2,2,-1,-9,-14,
  -16,-17,-15,-11,-10,-8,-6,-5,-5,-3,-2,1,1,0,-2,-2,-2,-2,-3,-3,-3,-2,-2,-2,-2,-1,-1,0,0,0,1,1,
  2,2,2,3,3,3,3,4,4,4,5,5,4,6,7,6,6,7,8,8,7,7,7,7,6,5,4,2,1,1,-1,-2,
  -2,-3,-7,-7,-4,-4,-8,-8,-7,-7,-7,-7,-6,-7,-6,-6,-6,-5,-5,-4,-5,-5,-3,-2,-3,-3,-2,-1,-1,-1,0,0,
  1,1,2,2,2,3,3,3,4,4,4,4,5,5,5,5,6,6,7,7,7,6,6,6,6,5,4,3,3,2,0,-1,
  -1,-2,-4,-5,-5,-5,-5,-5,-5,-5,-6,-5,-5,-5,-4,-3,-5,-6,-3,-2,-4,-5,-4,-2,-3,-2,-2,-2,-2,-2,-1,-1,
  0,0,0,0,1,2,2,2,2,3,4,4,4,5,5,5,6,6,6,7,7,6,6,6,6,5,4,3,2,1,0,0,
  -1,-3,-4,-5,-6,-5,-5,-5,-7,-6,-5,-4,-5,-5,-4,-4,-4,-3,-3,-3,-2,-2,-1,-2,-1,-1,-1,-1,0,1,0,-1,
  1,3,1,0,1,2,2,2,3,3,2,3,4,3,4,4,4,4,5,6,6,5,5,5,6,5,4,3,2,1,0,0,
  -2,-3,-4,-4,-6,-6,-6,-6,-6,-6,-7,-6,-5,-5,-5,-5,-5,-5,-4,-3,-3,-3,-3,-2,-1,-1,-1,-1,0,1,1,1,
  1,2,2,3,3,3,3,4,4,4,5,5,4,4,5,6,5,5,6,7,6,6,5,5,5,5,4,3,1,0,-1,-1,
  -2,-3,-5,-6,-7,-6,-5,-7,-7,-7,-7,-7,-6,-5,-6,-5,-5,-5,-4,-3,-3,-4,-3,-2,-2,-2,-1,-1,-1,0,0,1,
  1,1,2,2,2,3,4,4,4,4,5,6,6,6,6,6,6,7,7,7,7,7,6,6,7,6,3,2,3,2,-1,-2,
  -3,-3,-5,-6,-6,-6,-7,-7,-7,-8,-7,-7,-6,-6,-6,-5,-6,-5,-4,-4,-4,-4,-4,-2,-2,-2,-2,-1,-1,0,0,0,
  1,1,1,2,3,3,3,3,4,4,4,5,5,5,5,6,6,6,6,7,7,7,6,6,6,5,4,3,2,0,0,-1,
  -2,-3,-4,-5,-6,-5,-5,-6,-8,-7,-5,-6,-6,-6,-5,-5,-5,-5,-4,-4,-4,-3,-3,-3,-2,-2,-1,-1,-1,0,0,0,
  1,1,1,2,2,3,3,3,3,4,4,5,5,5,5,6,6,6,7,7,6,6,6,6,5,4,3,1,0,1,-1,-3,
  -4,-4,-5,-5,-5,-5,-6,-6,-6,-5,-5,-5,-5,-4,-4,-4,-4,-4,-4,-2,-2,-3,-3,-1,0,-2,-2,-1,0,0,0,0,
  1,1,2,2,2,3,3,3,4,4,5,4,4,5,6,6,6,6,7,6,5,6,5,4,4,3,1,0,0,-1,-3,-4,
  -4,-6,-6,-6,-5,-6,-7,-6,-6,-6,-5,-4,-5,-5,-4,-4,-4,-3,-3,-2,-2,-2,-1,-1,-1,0,0,0,1,1,2,1,
  2,3,3,3,3,4,4,4,4,5,5,5,5,6,6,6,6,6,5,5,5,5,4,3,2,0,0,-1,-2,-3,-4,-5,
  -6,-6,-6,-7,-7,-6,-6,-6,-5,-5,-5,-5,-5,-4,-4,-3,-3,-3,-2,-2,-2,-1,-1,-1,0,0,0,1,2,2,2,2,
  3,3,4,4,4,5,5,5,5,6,6,6,7,7,7,7,6,5,6,6,5,3,3,1,0,-1,-1,-3,-4,-5,-6,-6,
  -6,-6,-7,-7,-7,-6,-6,-6,-5,-5,-5,-4,-4,-4,-4,-3,-3,-3,-2,-2,-2,-1,-1,0,0,0,1,1,1,2,3,3,
  3,3,3,4,5,5,5,5,5,5,6,6,7,7,6,6,6,6,5,5,4,2,1,1,0,-2,-3,-4,-5,-5,-6,-6,
  -6,-6,-7,-7,-6,-6,-6,-6,-6,-6,-5,-4,-4,-4,-4,-3,-3,-2,-2,-1,-1,-1,0,1,1,1,2,2,2,3,3,3,
  3,4,5,5,5,5,5,6,6,6,7,6,6,6,6,6,5,4,3,2,0,0,-1,-2,-4,-5,-6,-7,-6,-5,-6,-6,
  -7,-5,-6,6,9,-2,-9,-6,-3,-6,-4,1,0,-5,-8,-6,-2,-2,0,-1,-4,-5,-2,-1,0,2,2,2,0,1,2,3,
  4,5,3,3,4,5,10,17,19,12,1,1,7,8,10,9,6,-2,-5,-4,-1,4,2,-2,-7,-10,-8,-6,-6,-5,-7,-9,
  -8,-9,-10,-6,-4,-5,-9,-7,-5,-7,-3,-1,-1,1,0,1,0,0,3,5,6,4,3,3,5,6,6,4,5,7,3,3,
  3,6,4,4,5,3,4,2,2,3,4,5,1,0,0,1,1,0,1,-2,-5,-5,-2,-2,-5,-5,-4,-7,-7,-4,-5,-5,
  -4,-6,-6,-6,0,-2,-4,-5,1,1,-3,-2,-2,1,2,2,-1,-4,-3,2,0,0,4,7,6,2,1,3,8,10,9,6,
  6,7,7,7,9,8,7,3,1,1,3,3,-1,-2,-2,-4,-4,-7,-6,-6,-5,-4,-5,-7,-9,-6,-4,-5,-6,-4,-6,-7,
  -3,-1,-1,0,0,-3,-1,-1,-2,0,0,1,-3,-2,1,1,-1,3,9,8,3,2,6,6,3,8,8,8,4,0,2,2,
  6,3,1,4,3,1,-2,3,1,-6,-2,-1,-4,-1,-5,-7,-3,3,5,-2,-5,-3,-1,-2,-1,1,0,-5,-7,-7,-4,0,
  -1,-4,-7,-4,-3,-2,-4,-3,-3,-3,-1,-3,-4,-4,0,5,9,5,2,5,5,5,4,10,11,8,5,5,6,4,6,5,
  4,2,3,2,1,0,-3,-1,-2,-5,-4,-3,-4,-4,-5,-5,-4,-4,-5,-4,-3,-5,-3,-3,-2,-3,-1,-1,1,2,-1,-2,
  0,0,-1,-2,-1,1,-1,-1,0,0,-1,-3,-1,-1,2,3,2,3,3,5,5,5,6,5,6,6,7,4,5,6,5,4,
  2,4,3,1,0,-3,-2,-2,-1,-4,-6,-4,-5,-8,-9,-6,-4,-6,-6,-5,-3,-4,-5,-6,-5,-2,-4,-3,-2,-2,-2,-2,
  1,2,2,3,2,2,5,4,3,6,7,7,5,3,6,7,4,1,5,6,2,3,2,1,2,3,1,-1,1,1,1,0,
  -1,-2,-3,-2,-3,-4,-7,-11,-11,-11,-10,-11,-12,-11,-13,-14,-13,-11,-11,-13,-11,-7,-4,-5,-7,-6,-3,-4,-3,0,4,3,
  4,8,8,6,7,11,15,16,17,21,24,24,23,21,20,23,26,27,26,29,29,23,17,17,14,3,-3,2,5,-4,-12,-12,
  -15,-24,-31,-31,-31,-32,-29,-26,-23,-23,-24,-25,-25,-23,-19,-18,-16,-11,-5,-5,-9,-8,-5,-6,-6,-1,4,4,5,9,10,8,
  7,12,19,24,26,26,29,33,33,29,25,29,37,40,39,42,43,34,23,20,18,5,-6,-3,6,1,-14,-21,-21,-28,-39,-44,
  -44,-41,-37,-31,-28,-27,-28,-31,-34,-30,-23,-24,-25,-17,-6,-6,-12,-11,-5,-4,-6,-2,3,2,1,4,8,6,3,6,14,20,
  22,21,22,24,25,25,24,23,28,37,40,38,38,36,26,18,16,11,-1,-6,3,7,-6,-18,-17,-20,-34,-41,-38,-38,-40,-35,
  -26,-23,-25,-27,-26,-24,-21,-21,-21,-16,-8,-4,-4,-3,1,1,2,3,3,0,-2,1,3,4,4,3,8,20,25,25,23,25,
  29,31,31,30,34,45,55,58,56,54,46,33,25,23,10,-7,-7,5,2,-15,-25,-26,-36,-51,-58,-57,-59,-56,-45,-34,-32,-32,
  -28,-26,-25,-26,-27,-25,-16,-7,-4,0,3,4,3,5,4,-1,-5,-4,-4,-5,-1,4,5,8,16,24,24,21,21,23,26,26,
  28,33,42,50,54,53,49,39,26,22,18,5,-10,-4,8,1,-17,-23,-24,-34,-49,-54,-54,-55,-49,-37,-29,-27,-26,-22,-18,-17,
  -21,-24,-19,-9,-6,-6,4,11,9,5,9,7,-5,-12,-7,-10,-16,-10,3,8,10,18,29,28,20,18,22,28,33,33,41,62,
  74,72,69,73,59,37,33,35,13,-12,-1,15,-2,-30,-32,-29,-49,-72,-75,-75,-80,-72,-52,-41,-36,-27,-20,-14,-15,-23,-30,-23,
  -10,-8,-8,9,24,20,14,16,14,-4,-14,-14,-15,-21,-15,1,5,4,13,24,22,13,11,12,18,25,30,35,51,68,68,64,
  64,57,37,29,31,17,-8,-6,12,1,-27,-34,-28,-42,-65,-70,-67,-69,-61,-43,-31,-28,-19,-11,-9,-11,-17,-24,-18,-5,-4,-7,
  9,27,25,15,16,13,-5,-19,-19,-25,-37,-30,-5,5,1,9,22,27,18,12,7,13,25,36,41,54,81,93,88,87,84,58,
  44,49,35,-5,-14,14,6,-34,-51,-43,-59,-85,-90,-88,-93,-82,-55,-38,-36,-26,-11,-3,-8,-20,-29,-18,-3,-2,-3,15,37,45,
  37,29,19,2,-13,-21,-26,-35,-35,-18,-2,0,1,10,20,16,8,4,5,13,26,31,37,57,75,75,76,77,62,46,48,44,
  9,-12,5,8,-29,-54,-47,-50,-74,-82,-74,-73,-70,-47,-26,-24,-23,-10,2,-2,-19,-22,-12,-1,-1,3,18,31,38,38,32,15,
  2,-6,-23,-43,-50,-46,-35,-20,-5,-2,7,19,25,15,4,3,13,25,30,35,59,84,88,91,106,97,67,73,82,38,-11,0,
  11,-37,-82,-78,-76,-97,-106,-98,-93,-80,-52,-34,-26,-21,-12,-1,0,-19,-29,-15,3,0,7,30,43,49,57,51,27,6,-2,-16,
  -40,-45,-40,-39,-32,-11,0,-3,9,22,17,5,3,4,13,21,21,33,60,74,77,88,93,74,67,76,52,1,-6,8,-25,-75,
  -75,-64,-84,-93,-79,-73,-69,-45,-23,-20,-19,-9,-1,-3,-13,-21,-14,0,2,4,22,37,37,42,43,27,7,-3,-17,-40,-54,-52,
  -47,-37,-19,-5,0,9,19,22,12,1,0,14,26,24,35,69,89,87,100,115,93,77,90,72,11,-7,11,-19,-77,-86,-77,-99,
  -111,-98,-90,-88,-61,-33,-26,-23,-10,-5,-3,-9,-21,-24,-7,2,5,20,40,45,50,57,39,9,-2,-6,-27,-45,-44,-37,-31,-17,
  -5,-5,3,17,21,8,0,1,10,20,19,23,45,70,72,77,87,79,63,70,65,19,-8,6,-2,-49,-74,-63,-68,-87,-85,-72,
  -67,-56,-31,-18,-19,-14,-3,-1,-6,-15,-19,-9,2,2,10,29,38,37,43,37,15,0,-5,-27,-51,-53,-46,-43,-29,-9,-3,3,
  17,23,15,5,2,6,19,23,25,46,76,85,91,104,100,81,82,85,41,-6,3,4,-48,-86,-77,-80,-101,-103,-89,-83,-72,-43,
  -26,-23,-16,-9,-6,-3,-14,-25,-17,2,3,8,30,44,43,50,51,28,3,-4,-15,-35,-42,-36,-36,-28,-9,-1,-2,7,19,14,
  5,1,5,10,18,21,29,52,67,70,79,85,67,59,69,51,3,-6,10,-16,-64,-68,-56,-72,-87,-74,-65,-65,-45,-21,-17,-18,
  -8,0,-2,-10,-19,-15,-3,0,1,18,35,33,34,43,32,8,-2,-9,-35,-51,-44,-42,-43,-21,-1,-2,3,19,24,9,0,3,
  10,18,21,27,54,78,80,88,104,94,70,77,76,27,-8,5,-2,-55,-82,-71,-78,-100,-94,-82,-80,-65,-37,-25,-23,-13,-3,-3,
  -7,-15,-19,-11,-1,3,10,30,42,42,46,43,23,2,-5,-17,-34,-40,-35,-33,-25,-9,-2,0,9,17,12,3,1,3,9,17,
  19,29,53,66,66,73,79,66,57,62,43,5,-5,6,-18,-59,-62,-54,-69,-82,-69,-63,-61,-42,-20,-17,-17,-8,1,-1,-10,-15,
  -13,-3,-1,3,16,30,32,35,39,29,8,-1,-8,-30,-49,-45,-38,-37,-25,-7,0,5,14,17,11,2,0,6,16,20,27,47,
  69,78,83,95,89,69,72,74,35,-7,2,6,-42,-78,-68,-68,-93,-96,-79,-75,-70,-42,-22,-17,-16,-6,2,0,-15,-23,-10,1,
  -5,2,29,42,36,41,49,29,4,0,-11,-32,-39,-31,-33,-31,-12,2,-1,2,15,15,6,0,0,5,14,19,22,41,60,62,
  67,78,67,52,58,55,17,-8,3,-2,-42,-62,-53,-60,-74,-71,-64,-61,-47,-26,-19,-16,-8,-3,0,0,-12,-18,-8,3,-1,6,
  25,33,29,34,36,17,1,-2,-18,-43,-45,-35,-39,-35,-10,5,-2,2,20,21,4,-4,1,12,18,20,31,56,71,76,86,90,
  72,62,73,56,9,-8,9,-10,-57,-72,-61,-72,-88,-82,-75,-72,-53,-30,-20,-18,-10,-2,3,-2,-18,-20,-2,2,-6,9,36,36,
  30,42,42,15,-1,-1,-17,-34,-32,-25,-31,-25,-4,2,-3,5,15,13,2,-2,3,9,15,15,24,45,56,55,64,69,54,46,
  54,41,6,-5,6,-11,-45,-53,-46,-57,-69,-61,-53,-53,-41,-21,-13,-14,-8,2,4,-7,-14,-11,-2,-2,-3,9,24,27,25,32,
  29,12,0,-4,-20,-39,-39,-31,-33,-26,-7,4,2,5,13,14,7,-3,-2,12,19,16,27,55,66,62,72,80,61,52,63,45,
  1,-5,11,-13,-56,-58,-49,-68,-79,-67,-64,-63,-44,-22,-20,-16,-5,2,2,-7,-16,-14,-3,-1,-4,10,27,31,29,37,33,13,
  2,-1,-16,-32,-29,-23,-25,-21,-5,2,2,6,13,10,3,-1,1,7,11,13,22,40,47,48,57,61,46,39,47,35,4,-5,
  5,-9,-39,-45,-39,-49,-60,-53,-48,-45,-35,-19,-12,-10,-6,-1,1,-3,-11,-13,-3,-2,-2,7,21,23,20,27,27,11,0,-3,
  -16,-33,-34,-27,-28,-23,-6,4,0,6,14,11,3,-3,1,8,15,15,22,44,57,55,62,69,55,42,55,45,5,-7,10,-6,
  -46,-51,-42,-56,-69,-59,-54,-55,-43,-22,-14,-13,-8,0,3,-2,-13,-15,-4,-1,-6,5,25,26,22,32,32,14,-1,0,-9,-25,
  -27,-20,-20,-20,-5,4,1,2,10,11,4,-2,-2,4,11,12,15,30,42,41,46,51,43,33,39,35,9,-6,3,-1,-28,-41,
  -34,-38,-50,-47,-41,-40,-32,-18,-11,-11,-7,0,3,-2,-10,-11,-2,1,-4,1,17,20,16,21,25,10,1,3,-7,-28,-30,-19,
  -23,-24,-11,2,1,2,9,11,6,0,-3,4,13,13,16,32,46,47,50,59,53,38,42,44,17,-6,1,4,-26,-45,-40,-39,
  -53,-57,-48,-45,-40,-25,-14,-13,-9,-1,2,-1,-8,-12,-7,-1,-2,-2,12,25,22,21,27,21,5,-1,-4,-16,-23,-18,-17,-19,
  -10,1,1,0,7,10,4,1,0,0,6,11,11,18,31,37,37,41,40,31,29,35,19,-2,-1,6,-14,-33,-29,-28,-39,-42,
  -35,-35,-34,-21,-10,-9,-8,-2,2,1,-4,-7,-7,-1,-2,-3,6,15,14,15,21,18,5,0,-2,-12,-23,-22,-19,-20,-14,-2,
  4,2,5,8,7,2,-3,-4,6,13,12,19,36,44,41,43,45,32,22,27,22,0,-7,6,3,-18,-24,-21,-30,-41,-40,-40,
  -42,-36,-24,-16,-13,-8,-1,3,1,-6,-9,-3,-1,-7,-3,10,14,10,16,20,9,0,0,-2,-12,-15,-10,-9,-9,-3,3,3,
  0,4,5,3,-1,-1,4,9,12,15,22,29,29,29,29,24,14,12,14,6,-5,-2,5,0,-11,-13,-12,-20,-27,-27,-27,-28,
  -23,-15,-11,-11,-7,-3,-2,-3,-6,-5,-1,1,0,2,6,6,6,8,7,2,-1,1,-2,-8,-9,-7,-8,-8,-3,0,-2,1,
  7,7,5,4,6,10,12,13,17,24,30,29,28,28,23,14,11,12,2,-5,0,5,-3,-11,-12,-13,-21,-27,-28,-27,-27,-21,
  -14,-11,-11,-10,-7,-6,-7,-9,-5,0,2,3,5,6,5,3,4,1,-2,-1,1,0,-2,-3,-2,-4,-5,-4,-3,-2,1,4,
  6,7,6,6,9,10,9,10,15,18,18,18,18,14,9,8,7,1,-2,0,2,-2,-6,-6,-8,-12,-14,-14,-13,-12,-10,-8,
  -7,-7,-6,-5,-5,-5,-5,-4,-2,-1,-1,0,0,0,-1,-1,-1,-1,-1,0,0,0,0,1,0,1,2,2,3,3,3,4,
  4,4,5,5,5,6,5,5,5,5,6,5,5,5,4,3,2,1,1,1,0,-1,-2,-3,-3,-4,-5,-5,-4,-5,-5,-6,
  -6,-6,-5,-5,-5,-5,-5,-4,-4,-4,-3,-3,-3,-2,-2,-1,-1,-1,0,0,0,1,1,1,1,2,3,3,3,4,4,4,
  4,5,5,6,6,6,6,6,6,6,5,5,5,5,4,3,2,2,1,0,-1,-2,-3,-4,-4,-4,-5,-5,-5,-6,-7,-7,
  -7,-6,-6,-5,-5,-4,-4,-4,-4,-4,-3,-2,-2,-2,-1,-1,-1,-1,0,0,1,1,1,1,2,2,3,3,3,4,4,5,
  5,5,5,6,6,6,6,6,6,6,6,6,5,4,3,2,1,0,0,-1,-2,-2,-3,-4,-5,-5,-6,-6,-6,-6,-7,-7,
  -6,-5,-5,-5,-5,-4,-4,-4,-4,-3,-2,-2,-2,-1,-1,0,0,0,0,0,1,1,1,2,2,2,3,4,4,4,5,5,
  5,6,6,6,6,7,7,7,7,7,6,5,5,4,2,1,0,0,0,-2,-3,-4,-5,-6,-7,-7,-7,-7,-6,-6,-6,-6,
  -6,-6,-5,-5,-5,-4,-4,-3,-3,-2,-2,-1,-1,-1,-1,-1,-1,0,0,0,1,1,1,2,2,3,4,4,4,4,4,5,
  5,6,6,7,7,7,7,6,5,5,5,4,3,3,2,1,0,-1,-1,-2,-4,-5,-6,-6,-6,-6,-6,-6,-6,-6,-6,-6,
  -6,-6,-5,-4,-4,-4,-3,-3,-2,-2,-2,-1,-2,-2,-1,-1,-1,0,0,1,1,2,2,3,3,3,3,4,4,5,5,6,
  7,7,8,8,7,6,6,6,5,4,4,5,3,2,1,0,-1,-3,-3,-4,-5,-6,-5,-5,-6,-6,-5,-5,-5,-6,-6,-6,
  -5,-5,-4,-4,-3,-3,-3,-2,-2,-3,-3,-2,-2,-2,-2,-1,0,0,1,1,1,1,2,2,3,3,4,4,5,6,6,6,
  7,7,6,6,6,6,5,4,5,5,3,3,3,1,0,-1,-2,-3,-3,-3,-3,-4,-4,-4,-5,-5,-5,-6,-6,-5,-5,-5,
  -4,-3,-3,-3,-3,-3,-3,-4,-3,-3,-4,-3,-2,-1,-1,0,0,1,1,1,1,1,2,3,3,4,6,6,6,7,7,6,
  6,6,6,5,5,5,5,3,3,3,2,1,0,0,-1,-2,-1,-1,-2,-2,-2,-3,-4,-5,-5,-5,-5,-5,-5,-4,-4,-3,
  -3,-3,-3,-4,-4,-4,-4,-4,-4,-3,-2,-2,-1,-1,0,0,0,0,0,1,2,2,3,3,5,5,6,6,5,5,5,5,
  4,4,5,5,4,3,3,3,2,1,2,1,1,1,1,0,0,0,0,-1,-2,-3,-4,-4,-4,-4,-4,-3,-3,-3,-4,-4,
  -5,-5,-5,-6,-6,-5,-5,-4,-3,-2,-2,-1,0,-1,-1,-1,0,1,1,2,3,4,5,5,6,6,5,6,6,5,3,4,
  4,3,1,2,2,1,1,1,1,1,3,3,3,2,2,2,1,0,-1,-1,-1,-2,-3,-3,-2,-2,-2,-2,-3,-4,-4,-5,
  -6,-5,-5,-5,-5,-4,-3,-3,-3,-1,-1,-1,-1,0,1,2,1,3,3,5,-3,1,7,4,4,5,4,2,2,1,1,-1,
  -1,0,-1,-2,-1,-1,0,1,1,1,1,1,0,1,0,0,0,0,1,1,1,2,2,1,1,0,-1,-7,-9,-3,-3,-4,
  -2,0,-2,-2,-2,-1,-1,0,-1,-2,-2,-1,0,1,2,6,2,-3,5,7,4,4,5,2,1,0,2,0,-2,-1,-2,-4,
  -2,-2,-3,-1,-1,1,0,3,0,0,3,-1,3,0,1,3,2,0,2,1,0,2,-1,-1,1,-5,-2,-3,-3,-4,-4,-1,
  -2,-1,0,-1,1,0,-9,-2,1,-2,-1,2,0,2,3,3,7,2,2,4,0,2,-1,-1,0,0,-3,-2,-1,-1,-2,0,
  0,0,1,0,2,0,3,1,2,1,1,1,0,1,3,2,1,4,2,4,0,-2,-1,-2,-5,-6,0,-6,-3,-2,-3,-2,
  -1,1,-4,1,2,-5,1,-1,-1,1,1,1,3,5,1,5,3,4,0,-1,3,-1,0,-4,-3,-1,-4,-5,-1,-3,-2,1,
  1,0,0,1,2,1,3,2,-1,2,3,2,3,4,2,2,4,3,-1,0,-2,-1,-3,-3,-1,-5,-1,-1,-4,-2,0,-2,
  -3,-1,-1,-2,1,-1,-3,-1,4,1,2,4,0,2,3,0,-1,0,0,0,-4,-1,-1,-5,1,-3,-3,0,-2,0,2,-1,
  2,2,1,1,1,0,1,4,3,4,3,3,1,4,5,0,0,1,1,-3,-1,-2,-5,-2,0,-2,0,-1,0,-2,-3,0,
  -3,-1,0,-1,0,0,2,2,2,3,-1,4,0,2,1,-1,-1,-3,-2,-3,-6,-4,-3,-2,-3,-2,-1,0,2,-2,1,2,
  -1,0,3,1,3,1,1,5,4,2,3,7,2,1,0,-1,1,-1,-3,1,3,-1,0,1,0,-1,-1,-2,-4,1,-1,-5,
  2,1,-3,-1,2,2,1,2,2,2,0,-1,-2,-2,-1,-1,-7,0,-2,-5,-3,-5,0,-3,-1,3,0,1,0,-1,1,1,
  -3,2,1,3,3,2,5,3,3,4,0,4,1,-1,0,3,-1,-2,1,-1,1,1,1,2,1,-1,-2,-1,1,-2,-3,2,
  2,2,0,0,2,1,0,1,2,-2,0,0,-3,-4,-5,-5,-5,-4,-3,-3,-3,-2,0,-1,0,0,2,1,0,1,0,0,
  0,0,2,3,4,4,4,4,2,1,2,0,-1,1,2,0,2,3,0,0,2,1,0,0,2,0,-1,0,-2,-1,2,1,
  0,1,3,0,1,1,-3,-2,-2,-1,-3,-4,-2,-5,-4,-4,-4,-4,-2,-1,-1,1,-1,-1,0,-1,-1,0,1,1,1,2,
  3,2,1,2,2,3,3,1,1,1,0,0,0,0,2,3,2,1,3,2,0,1,2,1,0,1,2,1,1,1,1,2,
  1,1,2,0,-1,-3,-1,-2,-5,-5,-5,-4,-4,-5,-5,-4,-3,-3,-1,0,-1,0,0,0,-1,-1,0,0,0,0,1,1,
  1,2,2,1,0,0,-1,-1,-1,-1,-1,-1,0,0,0,0,1,0,0,0,0,0,1,1,1,2,2,2,3,3,2,2,
  2,2,0,0,0,0,-2,-2,-2,-2,-3,-2,-2,-2,-2,-1,-1,-1,0,0,0,0,-1,0,0,0,0,0,1,1,1,1,
  1,0,0,0,-1,-2,-2,-1,-1,-1,0,0,0,0,0,1,0,0,0,0,1,1,1,2,3,2,3,3,2,2,2,2,
  0,0,0,0,-2,-2,-2,-3,-3,-3,-3,-2,-2,-1,-1,-1,0,0,0,0,-1,-1,0,0,0,0,1,1,1,1,1,1,
  0,0,-1,-1,-1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,2,2,2,2,2,2,1,0,0,
  0,0,-2,-2,-2,-2,-2,-2,-2,-2,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,0,0,0,
  -1,-1,-1,-1,-1,-1,0,0,0,0,1,0,0,0,0,0,1,1,1,2,2,2,2,3,2,2,2,2,0,0,0,0,
  -2,-2,-2,-2,-3,-2,-2,-2,-2,-1,-1,0,0,0,0,0,-1,-1,0,0,0,0,1,1,1,1,1,1,0,0,0,-1,
  -1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,2,2,2,1,2,1,0,0,0,0,-1,-2,
  -1,-1,-2,-2,-2,-2,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,0,0,0,0,-1,-1,-1,
  -1,-1,0,0,0,0,0,0,0,0,0,0,0,0,1,1,2,2,2,2,2,1,2,2,1,0,0,0,-1,-2,-2,-2,
  -2,-2,-2,-2,-2,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,0,0,0,-1,-1,-1,-1,-1,
  0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,2,2,1,1,1,1,0,0,0,-1,-1,-1,-1,-2,-2,
  -1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,0,0,0,0,-1,-1,-1,-1,-1,0,
  0,0,0,0,0,0,0,0,0,1,0,1,1,2,2,2,2,1,1,1,1,0,0,0,0,-1,-1,-1,-1,-2,-2,-2,
  -2,-1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,1,0,1,1,0,0,0,0,0,-1,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,0,1,0,0,0,0,0,0,0,0,-1,-1,-1,-1,-1,
  -1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,0,0,0,0,0,0,0,0,0,1,1,2,2,3,4,4,
  5,6,6,7,8,8,9,10,10,11,11,12,5,3,12,13,13,12,7,-1,1,6,6,3,-1,-2,-1,-2,-3,-6,-7,-7,
  -8,-9,-8,-8,-9,-10,-10,-9,-9,-10,-8,-8,-8,-8,-8,-7,-7,-7,-6,-5,-4,-3,-3,-1,0,2,0,-4,-4,0,6,8,
  9,7,6,6,7,8,7,8,9,10,11,12,12,10,10,11,9,8,8,8,7,6,6,5,3,1,0,-1,-2,-4,-4,-5,
  -5,-6,-8,-11,-13,-9,-10,-12,-10,-9,-8,-8,-12,-12,-12,-10,-8,-7,-6,-5,-4,-5,-6,-4,-3,-2,-4,-2,1,2,3,4,
  4,5,3,3,6,8,13,13,9,8,7,8,9,10,11,12,17,19,21,21,20,16,16,15,15,14,10,6,3,0,-6,-12,
  -16,-22,-26,-29,-30,-29,-28,-31,-28,-24,-21,-17,-14,-8,0,5,5,4,7,8,6,4,1,-2,-3,-3,-2,-3,-3,-2,-1,1,
  3,3,2,3,4,2,-1,-4,-7,-10,-10,-9,-8,-6,0,9,14,19,25,29,34,38,40,40,38,38,35,30,25,16,5,0,
  -2,-10,-22,-27,-29,-34,-37,-37,-39,-40,-37,-31,-27,-20,-13,-8,-1,6,10,9,9,11,11,8,5,-2,-9,-13,-9,-3,-3,-3,
  -4,0,4,6,6,5,6,6,4,1,-2,-6,-12,-12,-9,-11,-12,-8,1,8,12,19,24,30,34,36,37,37,34,29,27,27,
  20,7,-2,-2,-2,-13,-23,-23,-25,-29,-33,-38,-39,-37,-31,-26,-19,-12,-6,-1,7,11,12,11,14,11,6,3,1,-3,-8,-11,
  -11,-12,-10,-7,-3,1,5,8,11,12,12,9,6,3,-1,-6,-12,-15,-15,-12,-12,-12,-6,4,11,15,21,26,31,34,35,33,
  30,25,22,21,16,7,0,-1,-1,-10,-18,-22,-22,-26,-30,-33,-33,-31,-28,-23,-18,-13,-7,1,9,13,13,13,17,16,9,3,
  0,-4,-9,-12,-14,-14,-14,-10,-5,0,3,8,11,14,15,14,10,6,1,-2,-7,-13,-17,-17,-14,-13,-11,-6,2,10,16,21,
  25,28,31,32,29,23,18,17,17,10,1,-1,3,1,-9,-15,-15,-16,-20,-26,-31,-30,-28,-26,-24,-18,-12,-5,3,10,12,14,
  17,19,14,8,4,2,-5,-10,-13,-14,-14,-13,-11,-6,-2,2,6,11,13,13,13,14,10,3,-1,-2,-7,-15,-19,-16,-13,-13,
  -11,-3,5,11,17,22,25,27,27,27,24,16,10,11,12,5,-4,-3,4,2,-7,-12,-9,-10,-18,-26,-27,-26,-25,-25,-21,-15,
  -9,-2,6,11,12,15,18,18,12,4,3,1,-5,-12,-14,-12,-11,-12,-11,-6,0,1,4,10,13,12,11,13,12,8,1,-3,
  -4,-9,-16,-19,-16,-14,-12,-7,0,6,14,21,25,23,23,25,24,16,4,3,9,6,-6,-7,4,8,-1,-7,-5,-3,-9,-19,
  -24,-24,-23,-24,-22,-18,-10,-3,5,11,13,15,18,18,11,4,2,1,-5,-11,-13,-11,-9,-10,-11,-7,0,2,0,3,12,15,
  11,10,14,15,8,0,-3,-4,-11,-19,-20,-19,-18,-15,-6,1,7,16,27,29,27,25,28,27,14,1,2,9,3,-9,-7,8,
  10,-3,-9,-3,-4,-15,-27,-30,-29,-29,-30,-27,-18,-8,0,9,16,18,20,25,22,11,4,4,0,-10,-17,-16,-13,-12,-16,-15,
  -6,2,1,-1,5,13,14,10,10,14,15,8,-2,-3,-4,-11,-20,-21,-17,-16,-14,-6,2,8,18,28,29,25,26,30,25,11,
  0,3,9,1,-12,-7,10,10,-5,-9,-1,-2,-16,-28,-30,-28,-28,-31,-28,-17,-6,1,8,16,19,22,23,20,12,5,3,-1,
  -9,-17,-16,-12,-13,-15,-13,-6,1,0,0,8,18,19,15,16,22,21,10,0,-3,-6,-18,-29,-30,-27,-25,-20,-9,2,13,25,
  39,44,40,38,40,37,19,0,3,12,3,-17,-9,13,14,-6,-11,-2,-3,-21,-41,-44,-38,-41,-47,-41,-25,-11,0,12,21,27,
  31,34,29,17,7,4,-2,-13,-23,-24,-18,-18,-21,-20,-10,1,1,-1,7,17,18,15,16,20,20,10,0,-3,-6,-16,-27,-29,
  -25,-23,-20,-10,2,11,23,36,41,37,37,40,36,20,2,3,12,5,-14,-11,10,15,-3,-13,-4,-1,-18,-38,-42,-38,-38,-43,
  -40,-27,-12,0,11,19,25,29,33,29,17,8,5,-1,-12,-22,-22,-17,-17,-22,-20,-8,-1,-1,-1,9,22,26,23,23,26,28,
  20,4,-7,-9,-19,-35,-42,-40,-34,-28,-17,-2,13,31,50,59,55,53,55,53,33,7,3,14,9,-17,-18,11,21,-2,-16,-5,
  -2,-23,-50,-59,-54,-55,-61,-59,-40,-19,-5,11,27,36,40,45,44,29,12,6,2,-13,-29,-33,-27,-24,-29,-29,-18,-1,2,-2,
  6,21,26,21,19,25,27,20,5,-6,-7,-15,-32,-41,-36,-32,-28,-19,-2,11,26,45,55,52,49,52,51,33,9,2,12,9,
  -12,-19,5,21,3,-15,-8,0,-18,-44,-55,-53,-52,-55,-55,-41,-21,-5,8,23,32,37,42,41,27,13,7,3,-10,-28,-32,-24,
  -21,-29,-29,-16,-2,0,-2,7,27,37,31,27,34,40,29,8,-5,-10,-22,-41,-55,-52,-47,-41,-26,-4,12,31,58,79,74,67,
  70,73,53,17,0,15,20,-10,-31,0,31,12,-22,-17,0,-15,-57,-80,-75,-68,-75,-81,-63,-32,-8,8,28,45,51,57,58,44,
  20,8,6,-10,-34,-45,-37,-29,-35,-41,-27,-3,3,-2,3,23,34,28,24,30,36,28,11,-5,-9,-16,-34,-49,-50,-44,-38,-26,
  -8,7,26,52,70,67,62,65,69,53,20,-1,12,20,-6,-28,-4,27,12,-17,-15,0,-14,-48,-68,-66,-64,-71,-73,-58,-34,-14,
  5,25,40,44,51,55,42,20,10,8,-8,-29,-39,-34,-29,-32,-37,-27,-8,0,-2,4,27,44,41,36,40,49,44,19,-3,-9,
  -18,-45,-66,-68,-60,-56,-42,-18,7,30,65,93,97,87,88,95,80,37,3,12,27,0,-36,-16,32,27,-18,-24,-2,-11,-57,-91,
  -95,-90,-97,-101,-87,-56,-25,2,29,49,61,69,76,64,36,17,11,-5,-33,-53,-49,-40,-42,-50,-44,-16,3,-2,-3,19,38,39,
  32,34,42,43,26,3,-9,-11,-29,-57,-66,-56,-51,-45,-25,0,21,48,77,89,82,79,85,80,50,9,2,22,15,-25,-30,15,
  35,0,-26,-9,1,-31,-73,-88,-81,-81,-93,-91,-62,-30,-8,14,40,53,57,67,65,44,18,10,3,-19,-42,-48,-39,-34,-41,-44,
  -28,-6,2,-2,7,35,53,50,43,49,59,52,22,-7,-14,-22,-53,-82,-84,-70,-63,-48,-16,11,40,79,110,112,101,102,109,85,
  37,2,12,25,-2,-41,-15,36,29,-17,-23,-1,-14,-62,-99,-104,-100,-106,-114,-96,-60,-26,0,31,57,65,73,83,70,38,17,13,
  -5,-34,-54,-52,-45,-44,-51,-47,-24,-1,-1,-1,14,34,40,36,36,41,44,35,13,-8,-14,-22,-46,-67,-63,-54,-48,-33,-8,13,
  36,67,89,87,78,80,83,62,22,-2,10,20,-8,-34,-6,32,19,-17,-16,2,-13,-55,-80,-79,-78,-86,-88,-71,-44,-20,3,27,
  45,52,59,65,52,29,14,9,-6,-28,-43,-41,-35,-34,-38,-35,-20,-3,2,0,11,36,48,46,43,48,53,45,20,-7,-17,-25,
  -52,-79,-78,-65,-59,-45,-12,15,39,74,106,108,96,96,99,80,34,-1,7,23,-3,-40,-17,35,31,-13,-22,1,-5,-54,-93,-99,
  -93,-99,-109,-96,-62,-30,-2,27,48,60,72,80,66,40,20,13,-3,-28,-47,-51,-44,-41,-44,-43,-29,-7,1,0,8,22,33,36,
  34,33,37,40,26,1,-12,-14,-30,-54,-63,-56,-49,-40,-21,0,21,47,73,85,79,73,77,74,46,7,-2,16,11,-23,-28,11,
  32,5,-18,-5,4,-22,-60,-77,-75,-73,-82,-84,-63,-34,-11,8,28,44,52,58,60,44,21,11,8,-11,-32,-40,-35,-32,-35,-37,
  -29,-15,-3,-1,2,14,31,41,43,41,43,47,43,24,-1,-15,-22,-42,-68,-76,-65,-56,-44,-20,8,31,62,95,106,92,86,93,
  87,44,0,-2,20,7,-33,-29,20,37,2,-19,-3,3,-33,-76,-93,-87,-90,-103,-100,-68,-36,-16,11,41,55,61,71,72,49,26,
  16,6,-16,-39,-46,-42,-40,-43,-42,-31,-17,-10,-2,7,12,20,31,38,33,31,37,36,19,0,-11,-18,-33,-53,-59,-51,-46,-37,
  -16,8,25,46,73,84,75,68,71,66,37,1,-3,13,6,-24,-24,14,31,4,-15,-2,4,-23,-57,-71,-71,-72,-79,-78,-59,-32,
  -12,7,29,42,48,58,58,40,21,15,7,-13,-32,-35,-32,-33,-37,-33,-23,-15,-11,-3,8,16,23,34,45,46,40,40,43,30,
  4,-16,-22,-33,-59,-74,-66,-54,-45,-25,1,25,52,82,98,92,83,84,83,54,12,-6,10,13,-18,-35,2,38,16,-17,-9,9,
  -15,-62,-85,-81,-82,-95,-99,-74,-44,-23,0,31,48,53,64,71,56,31,15,11,-4,-30,-44,-37,-34,-40,-41,-29,-19,-14,-7,4,
  8,10,19,31,32,27,26,33,30,14,-5,-10,-14,-31,-49,-50,-43,-40,-31,-12,6,22,47,71,75,65,65,71,58,24,-3,1,
  13,-4,-30,-14,23,25,-4,-10,4,-2,-35,-62,-68,-66,-70,-71,-59,-37,-18,1,25,38,35,36,45,40,16,1,2,1,-14,-28,
  -25,-17,-19,-24,-20,-12,-8,-7,-1,5,10,13,21,28,26,20,24,32,22,2,-4,2,-6,-34,-49,-43,-35,-39,-36,-18,5,30,
  54,72,77,79,83,81,59,19,1,14,16,-19,-33,4,37,12,-17,-11,-1,-28,-64,-83,-82,-78,-71,-64,-47,-21,4,25,36,34,
  30,36,38,18,-5,-3,8,-2,-22,-22,-13,-14,-24,-30,-25,-17,-12,-7,0,8,13,18,22,22,14,10,14,16,3,-7,-1,6,
  -4,-22,-24,-16,-19,-29,-25,-11,3,19,37,50,58,62,67,63,41,12,5,16,5,-24,-21,17,27,-3,-16,-4,-8,-38,-60,-66,
  -63,-57,-49,-36,-19,-4,9,22,26,14,8,18,21,2,-9,4,14,2,-11,-10,-9,-13,-20,-25,-23,-16,-9,-3,5,13,20,27,
  30,25,15,9,13,12,-7,-19,-6,8,-5,-24,-17,-4,-12,-25,-23,-11,4,21,37,52,66,74,79,73,46,10,7,21,0,-35,
  -16,28,25,-11,-19,-10,-25,-58,-76,-77,-71,-57,-40,-27,-12,1,12,19,16,2,2,18,21,4,2,17,18,2,-12,-14,-15,-20,
  -25,-26,-21,-12,-5,-2,2,8,14,19,20,17,14,14,13,6,-9,-18,-10,-1,-11,-19,-5,9,2,-12,-12,-1,8,12,18,31,
  48,57,59,54,35,11,10,16,-6,-31,-10,27,17,-15,-17,-7,-24,-51,-61,-57,-49,-35,-20,-11,-7,-3,4,9,1,-9,-1,17,
  19,9,11,18,11,-2,-10,-15,-20,-16,-12,-14,-15,-5,3,0,-4,1,12,16,17,19,23,23,18,11,-4,-20,-16,-7,-17,-28,
  -12,13,12,-5,-9,0,9,9,9,23,49,66,69,66,49,20,13,22,-2,-37,-16,33,28,-12,-21,-13,-32,-61,-70,-67,-59,-37,
  -15,-8,-11,-11,-2,6,-3,-14,-3,26,31,15,12,19,11,-7,-14,-18,-21,-18,-11,-12,-15,-7,4,2,-3,0,11,13,9,10,
  16,17,13,11,5,-9,-14,-8,-13,-27,-22,1,11,2,-3,4,12,10,3,9,29,43,49,54,48,25,13,21,10,-25,-21,19,
  26,-7,-20,-12,-25,-49,-53,-48,-45,-31,-8,-1,-13,-17,-7,0,-4,-7,0,17,26,18,6,7,6,-5,-13,-10,-9,-11,-5,-2,
  -12,-15,-2,7,-2,-3,15,22,7,1,11,15,9,10,12,3,-7,-9,-13,-29,-35,-17,5,8,2,6,21,25,8,-2,19,46,
  51,56,68,53,19,18,27,-10,-42,-2,41,12,-26,-20,-20,-52,-65,-52,-50,-45,-15,3,-11,-28,-23,-10,-4,-4,-2,14,32,29,
  9,1,5,-2,-11,-6,-1,-10,-11,-1,-6,-23,-19,2,5,-4,3,18,15,3,4,11,6,-1,4,7,1,-3,-3,-13,-25,-23,
  -9,0,2,2,10,25,26,5,-3,19,39,36,41,52,34,13,21,17,-23,-30,17,34,-5,-26,-15,-25,-48,-46,-35,-35,-25,-3,
  0,-20,-30,-20,-3,3,1,4,18,25,13,-1,0,3,-2,0,6,-3,-15,-11,-3,-9,-16,-7,6,2,-6,4,17,12,5,12,
  17,6,-5,-2,0,-3,-1,2,-9,-21,-20,-12,-8,-7,1,20,39,33,4,1,27,39,33,50,64,38,20,32,12,-37,-25,32,
  32,-16,-28,-19,-44,-63,-45,-33,-41,-26,0,-8,-36,-39,-17,3,9,10,13,20,19,7,-1,0,3,3,6,4,-10,-20,-14,-6,
  -10,-14,-4,7,3,-4,0,8,6,3,13,18,4,-7,-3,-1,-5,-1,3,-4,-12,-10,-9,-11,-9,-2,14,34,31,3,1,24,
  29,21,38,52,29,16,29,8,-34,-17,33,23,-20,-24,-17,-41,-50,-27,-21,-33,-20,0,-14,-35,-26,-3,7,9,10,8,8,11,
  6,0,2,5,3,3,1,-11,-18,-8,0,-6,-11,-4,2,-2,-1,8,7,0,6,19,18,6,-1,-2,-5,-6,-4,-5,-7,-5,
  -6,-12,-14,-12,-5,18,43,34,5,9,38,32,18,45,61,32,23,38,3,-45,-12,43,19,-33,-30,-25,-55,-54,-21,-21,-40,-22,
  0,-22,-45,-26,4,13,14,10,1,0,8,10,8,9,6,1,1,-2,-14,-16,-6,0,-7,-11,-9,-3,0,3,7,7,2,0,
  8,13,8,0,-3,-5,-7,-8,-8,-7,-3,-1,-4,-6,-9,-7,14,37,30,7,12,30,22,16,38,43,19,19,30,-4,-36,-2,
  34,4,-30,-20,-19,-41,-36,-13,-18,-27,-12,-8,-28,-34,-14,6,9,3,-5,-3,6,9,3,4,10,8,2,-2,-6,-8,0,6,
  -2,-12,-5,5,1,-5,3,11,7,-1,-4,-1,5,6,2,-7,-15,-12,-6,-6,-8,-5,2,6,3,-8,-7,22,48,34,12,22,
  34,22,23,44,37,18,29,29,-18,-37,13,37,-7,-34,-19,-24,-45,-32,-14,-25,-30,-16,-22,-43,-34,-4,6,-2,-7,-6,0,6,
  6,3,8,12,6,-2,-3,-1,1,6,6,-2,-4,2,4,2,-1,0,4,5,-3,-9,-5,0,-4,-4,-3,-10,-13,-6,-1,-6,
  -5,7,13,6,-3,1,22,34,23,16,25,23,11,19,34,24,13,25,18,-18,-20,20,24,-14,-25,-10,-20,-35,-23,-11,-21,-25,
  -18,-25,-34,-19,-1,0,-8,-12,-8,0,3,0,3,9,6,-2,1,9,6,4,7,7,1,2,3,1,-1,0,-2,-2,-3,-6,
  -7,-8,-12,-11,0,2,-13,-16,-2,3,-4,-2,11,19,14,3,3,22,38,32,22,26,23,15,27,39,22,18,36,17,-25,-14,
  30,21,-23,-28,-15,-28,-36,-22,-18,-27,-26,-26,-37,-36,-14,-2,-11,-23,-20,-8,0,-2,-3,8,13,2,-3,9,19,15,7,4,
  3,6,8,1,-4,0,-1,-6,-6,-4,-4,-3,-4,-13,-14,1,6,-6,-11,-1,4,0,1,8,15,15,6,2,15,28,26,22,
  22,16,14,27,30,15,16,30,12,-21,-10,22,11,-22,-21,-9,-22,-29,-16,-11,-22,-25,-25,-31,-26,-12,-9,-17,-21,-15,-5,-1,
  -3,-2,8,10,0,-1,10,14,6,3,5,1,0,3,3,-2,-1,-1,-6,-6,-3,-4,-3,-1,-9,-16,-3,8,-1,-9,-2,3,
  0,0,7,16,19,12,5,17,34,34,30,34,28,17,28,39,21,14,31,19,-22,-19,22,17,-23,-25,-10,-23,-37,-23,-15,-27,
  -32,-33,-38,-36,-18,-8,-16,-23,-16,-5,-2,-2,2,9,9,-1,-3,7,13,7,2,3,2,0,4,5,-1,-1,2,-2,-5,0,
  1,-4,-4,-1,-8,-10,0,4,-5,-8,-2,2,1,3,10,17,16,9,11,25,31,26,26,24,15,16,26,21,9,18,21,-5,
  -19,6,19,-6,-24,-14,-13,-28,-28,-16,-18,-25,-25,-27,-27,-17,-5,-8,-15,-13,-5,-2,-4,-4,1,6,1,-6,0,9,8,0,
  1,5,3,2,4,4,1,3,1,-5,-2,3,-3,-10,-3,-4,-16,-13,2,1,-11,-7,4,5,4,12,20,24,21,14,18,31,
  33,28,29,25,13,19,33,23,11,23,22,-12,-21,9,17,-17,-31,-17,-20,-35,-28,-15,-18,-26,-27,-28,-27,-15,-8,-11,-19,-19,
  -11,-5,-7,-7,0,5,-2,-7,4,13,7,1,6,8,3,2,8,6,0,0,1,-3,-4,-3,-5,-8,-6,-5,-9,-9,0,3,
  -1,-1,6,8,6,8,15,20,17,8,9,23,26,20,21,22,13,13,24,21,6,14,19,-7,-24,2,17,-9,-24,-11,-10,-23,
  -19,-10,-13,-19,-19,-22,-25,-17,-9,-11,-17,-17,-12,-5,-5,-7,-1,5,2,-5,1,11,8,2,6,8,3,3,6,2,-3,0,
  1,-8,-10,-4,-3,-9,-5,1,-5,-11,0,11,4,-3,4,10,5,4,12,20,20,12,9,19,30,28,26,27,19,10,20,26,
  11,6,21,10,-22,-14,20,12,-19,-19,-7,-18,-27,-16,-13,-24,-26,-24,-31,-31,-16,-9,-17,-24,-17,-8,-6,-7,-3,5,5,-4,
  -3,9,13,5,2,6,4,0,2,3,-1,-1,-1,-4,-5,-1,1,-2,-3,1,2,-4,-5,3,6,-1,-4,2,6,3,4,11,
  16,16,9,9,17,22,19,18,17,10,8,17,19,8,10,20,6,-16,-2,20,6,-17,-14,-7,-17,-23,-15,-12,-19,-22,-23,-25,
  -20,-10,-9,-15,-16,-11,-5,-3,-3,-2,5,4,-3,-2,6,8,1,-1,3,0,-3,0,3,0,0,4,1,-3,1,5,0,-3,
  1,2,-8,-10,1,6,-2,-5,3,7,6,6,11,19,20,8,4,17,26,22,20,20,14,13,24,27,13,15,28,9,-20,-5,
  23,7,-23,-21,-10,-22,-28,-18,-16,-22,-24,-26,-28,-22,-12,-11,-16,-17,-14,-8,-4,-5,-4,3,2,-8,-6,6,7,-1,-1,5,
  3,-1,3,7,5,3,3,3,-1,-1,2,-1,-5,-2,0,-6,-9,0,7,2,-3,0,5,5,3,6,11,13,7,3,12,22,
  21,18,19,14,11,20,23,11,9,18,9,-14,-9,12,6,-16,-16,-7,-15,-22,-15,-10,-14,-17,-17,-21,-18,-10,-6,-9,-12,-11,
  -8,-5,-5,-6,-3,1,-4,-6,0,6,3,1,5,7,4,5,6,5,3,3,1,-4,-4,1,-1,-7,-4,1,-4,-8,0,6,
  -1,-7,-3,2,3,4,7,10,12,11,10,17,26,26,22,21,17,13,19,25,14,5,15,14,-10,-16,7,14,-10,-21,-9,-9,
  -23,-20,-10,-13,-19,-17,-18,-24,-19,-9,-9,-14,-15,-12,-8,-7,-8,-4,2,2,-4,-1,7,8,4,4,7,6,3,3,2,-1,
  0,1,-1,-3,-1,0,-2,-4,-3,-3,-4,-3,-1,-2,-6,-5,2,5,4,6,10,11,10,8,12,18,18,15,14,11,8,12,
  17,12,5,9,12,-2,-11,1,11,-1,-12,-7,-5,-13,-16,-10,-9,-11,-10,-13,-18,-17,-10,-8,-11,-11,-9,-7,-6,-6,-5,1,
  6,4,1,4,7,5,2,4,4,2,1,1,-1,-2,2,2,-2,-3,-1,-5,-8,-4,-3,-7,-7,-1,0,-6,-4,6,9,5,
  6,10,11,10,9,10,17,20,16,13,13,12,11,16,18,9,6,13,10,-7,-8,8,10,-7,-13,-6,-8,-18,-18,-13,-12,-12,
  -13,-16,-20,-18,-13,-10,-9,-9,-7,-4,-2,-4,-4,3,8,4,0,2,4,3,1,2,3,2,2,2,-1,-1,0,-1,-3,-5,
  -5,-4,-4,-2,-3,-2,0,1,-1,-2,1,5,5,3,4,6,8,6,6,11,14,12,9,9,10,8,10,13,12,6,7,10,
  4,-6,-2,7,3,-8,-9,-5,-8,-13,-12,-9,-10,-10,-10,-12,-14,-12,-8,-6,-5,-4,-1,0,0,-1,-1,1,3,2,0,0,
  2,3,1,1,1,2,0,-1,-2,-3,-3,-3,-3,-3,-3,-1,1,-2,-4,-2,1,0,-3,-1,4,6,3,2,4,7,7,7,
  9,13,14,11,10,11,11,11,14,16,11,6,9,9,0,-7,1,6,-2,-10,-8,-5,-11,-15,-13,-10,-11,-10,-9,-11,-13,-11,
  -7,-5,-5,-4,-3,-1,-1,-4,-5,-1,3,3,1,2,3,2,-1,-1,0,-1,-1,0,1,-1,0,0,0,0,0,0,0,1,
  1,0,0,1,0,0,0,-1,-1,-1,0,-1,-1,0,0,0,0,0,0,1,1,1,1,1,1,0,0,-1,-1,0,-1,-1,
  0,1,0,0,0,0,0,0,0,1,2,3,3,3,2,1,0,1,0,-1,-1,1,1,0,-1,0,-1,-2,-3,-3,-2,-1,
  -1,0,0,0,0,0,0,-1,0,1,1,1,0,1,0,0,-1,-1,-1,-1,0,0,-1,0,0,0,0,0,0,1,0,0,
  1,1,1,0,0,0,-1,0,-1,-1,-1,0,0,0,0,0,0,0,0,0,1,2,2,2,2,1,1,1,0,-1,-1,1,
  1,0,-1,0,-1,-2,-2,-2,-2,-1,0,0,0,-1,0,0,0,0,0,1,1,1,0,0,0,0,0,0,0,0,0,0,
  0,-1,0,0,0,0,1,1,0,0,0,1,0,0,0,0,0,0,-1,-1,-1,-1,0,0,0,0,1,1,0,0,1,2,
  2,2,3,2,1,1,1,0,-2,0,2,0,-1,-1,-1,-2,-3,-2,-2,-2,-1,0,0,-1,0,1,1,1,2,2,3,3,
  3,2,2,3,1,2,3,2,1,2,1,1,2,2,3,2,2,2,3,1,1,2,2,1,2,2,1,1,2,1,0,1,
  1,2,0,1,2,2,3,2,1,3,4,3,4,5,4,3,3,2,1,1,1,3,1,2,2,1,0,-1,-1,1,0,1,
  1,0,2,0,1,0,0,2,2,1,1,2,2,2,1,0,2,2,1,2,1,2,1,3,2,2,3,3,2,2,2,2,
  5,2,1,1,3,1,1,2,1,1,2,2,1,0,1,2,4,3,1,1,3,3,2,3,3,3,3,2,1,-1,-1,3,
  3,0,0,1,0,-1,0,0,-1,1,3,2,0,1,1,2,3,2,2,3,3,1,1,2,1,3,1,1,1,0,0,0,
  0,1,0,2,0,0,2,1,1,1,1,2,1,2,3,1,2,1,2,2,2,0,0,1,1,2,2,4,2,1,2,3,
  2,2,4,4,2,2,2,0,-1,1,2,3,1,0,0,0,0,0,0,-1,1,1,2,-1,1,2,1,1,1,2,3,1,
  2,1,2,2,2,2,3,1,2,1,2,2,1,1,1,1,2,2,2,1,2,2,1,1,1,1,0,1,0,0,1,2,
  -1,1,0,1,1,3,2,2,2,1,4,2,2,5,3,2,3,3,2,1,1,3,3,1,1,1,-1,-1,-1,0,0,0,
  2,0,-1,0,0,1,1,0,1,1,2,1,2,0,1,2,1,1,1,3,1,2,1,1,1,3,3,2,2,3,1,3,
  2,2,1,1,1,0,2,0,1,1,1,1,0,1,0,0,1,2,1,2,3,1,1,1,3,5,2,2,2,2,0,1,
  5,2,1,1,0,1,0,1,1,1,0,1,1,-1,0,-1,0,2,0,1,0,2,1,0,1,1,1,-1,0,0,1,2,
  1,0,3,2,1,-1,1,3,2,0,3,2,1,2,2,0,2,2,1,2,1,1,2,1,2,0,0,3,4,2,2,2,
  2,1,3,2,1,2,4,3,-1,0,2,2,1,0,-1,0,0,1,0,0,0,0,-2,0,1,-1,2,1,2,1,0,2,
  1,1,5,1,3,2,3,1,1,3,2,3,2,2,1,2,3,1,1,2,2,1,2,0,1,1,0,1,-2,0,0,2,
  0,1,0,2,1,0,0,1,0,3,3,2,1,2,3,3,2,3,1,2,1,1,5,1,3,0,1,1,3,1,2,0,
  3,2,0,1,2,3,1,0,1,1,2,0,1,3,2,1,1,3,2,1,2,0,1,3,1,2,1,0,1,1,1,0,
  -1,2,0,1,0,-1,0,1,-1,2,0,1,1,0,4,0,3,1,4,4,2,2,3,2,5,5,4,4,6,4,2,1,
  4,5,2,3,1,0,1,3,0,0,-1,-1,0,-1,1,-1,0,1,-2,1,-2,-2,-1,1,1,0,0,0,2,0,4,1,
  1,3,2,1,0,2,1,2,1,1,1,1,2,-1,-1,-1,0,2,2,0,1,1,1,3,3,2,2,2,4,4,4,0,
  3,2,3,6,4,3,3,4,3,2,2,2,2,3,1,1,-1,0,1,-1,0,-1,1,0,-3,2,-2,1,2,1,-1,-2,
  1,0,4,1,0,1,2,2,3,2,1,1,2,2,3,4,0,3,2,3,3,2,3,0,0,2,4,0,1,3,1,-3,
  3,-1,0,-1,2,-4,2,9,4,1,1,4,2,0,5,3,2,5,6,4,1,3,4,2,4,4,2,2,0,1,-2,1,
  0,0,-3,2,1,-2,-1,0,0,-1,-1,2,1,0,1,0,-1,1,2,1,-2,2,5,-1,4,3,4,1,0,3,2,1,
  -1,2,-2,2,6,0,4,2,4,-1,0,5,0,1,-1,6,2,-1,5,2,-1,0,1,0,3,3,1,-3,0,3,0,1,
  -1,1,1,1,2,6,-1,1,0,2,1,4,1,0,-1,4,2,1,3,1,1,2,3,0,2,-2,2,1,0,2,2,-2,
  3,0,0,-1,1,5,2,0,3,3,-1,3,3,0,0,3,3,-1,-2,4,-1,0,4,1,0,0,1,5,0,0,2,1,
  -2,5,1,0,0,2,2,1,2,3,-1,-2,3,2,5,3,1,2,-1,1,1,2,1,2,1,3,3,3,1,0,3,3,
  0,2,1,2,0,2,2,-1,0,0,1,1,1,3,-1,0,3,1,1,0,0,2,1,2,3,0,-2,1,2,1,3,1,
  1,1,1,2,2,2,6,0,1,1,2,4,3,5,4,2,2,6,7,3,3,2,0,2,2,4,1,2,0,2,1,0,
  0,-4,-1,-3,-2,-5,-12,-6,-1,-2,-1,1,0,4,1,3,3,0,6,3,4,10,3,4,5,7,0,5,6,6,7,4,
  3,1,4,2,-1,2,1,-2,1,2,0,3,-1,-1,2,2,2,1,-1,3,2,1,2,2,0,1,2,3,3,2,3,2,
  1,3,2,-1,3,0,1,1,1,1,-1,2,2,0,1,1,-1,0,0,1,1,3,2,1,0,0,2,1,-2,2,-1,3,
  2,0,1,1,3,-1,1,-1,0,2,2,0,0,0,0,1,2,1,-1,-2,-1,3,2,1,2,0,3,4,2,1,1,2,
  4,1,5,5,2,1,3,3,2,2,2,2,2,2,1,1,2,2,1,1,3,1,1,2,0,-2,2,2,0,-1,-1,1,
  -1,-1,0,1,1,-2,0,3,3,1,1,1,0,0,2,2,2,1,2,1,0,4,2,2,1,3,2,2,4,1,2,1,
  1,2,1,3,0,2,1,4,2,4,1,1,2,3,2,2,1,4,2,3,4,6,4,2,3,4,1,3,6,4,0,1,
  2,1,1,1,-1,0,2,1,2,3,0,0,-1,1,2,1,0,2,1,2,3,2,2,3,2,0,1,2,3,1,1,2,
  2,0,0,1,2,0,1,0,-1,2,1,1,0,1,0,-1,0,0,0,1,4,3,2,1,3,3,3,3,5,2,1,5,
  3,5,2,4,2,2,4,2,0,3,3,-1,0,4,3,0,1,-1,0,0,3,2,0,1,1,1,2,3,3,1,0,2,
  1,1,1,1,0,0,2,1,0,2,1,-1,0,3,2,2,2,1,-1,0,3,2,1,2,1,2,4,3,2,-1,0,0,
  3,4,4,2,2,2,1,1,1,2,1,2,3,5,3,4,2,1,1,3,2,1,2,1,0,-1,3,1,0,-1,0,0,
  0,1,0,0,0,0,0,0,1,2,0,1,1,1,2,2,1,1,2,1,1,2,1,3,1,3,4,2,1,5,3,1,
  6,2,2,4,4,1,2,4,1,0,3,1,0,1,3,1,-3,-7,-9,-7,-4,-3,-1,3,8,12,12,11,11,9,5,-2,
  -6,-9,-12,-14,-13,-10,-8,-3,5,10,11,13,17,20,17,13,9,9,10,5,-3,-3,2,0,-8,-11,-10,-10,-15,-19,-19,-15,
  -12,-11,-8,-2,5,8,12,14,13,11,9,7,0,-6,-9,-10,-12,-13,-11,-7,-2,2,3,5,9,9,6,1,0,-1,-6,-11,
  -11,-7,-3,-2,1,8,15,18,15,13,13,9,1,-7,-12,-15,-19,-19,-17,-14,-8,2,12,16,19,24,29,29,23,15,14,17,
  12,1,-5,1,3,-6,-16,-17,-15,-20,-28,-32,-30,-24,-20,-16,-9,2,11,17,21,24,21,17,13,6,-5,-13,-16,-17,-19,-19,
  -14,-7,0,5,7,9,14,14,6,1,-1,-3,-8,-12,-11,-6,-2,-1,3,11,17,18,15,14,13,8,-1,-9,-13,-17,-20,-21,
  -18,-12,-6,4,14,18,21,26,31,31,23,15,16,19,11,-2,-5,3,2,-10,-18,-17,-16,-23,-31,-34,-29,-24,-20,-16,-7,5,
  14,19,22,24,21,17,11,4,-6,-14,-17,-18,-21,-20,-13,-6,0,4,8,13,16,12,5,2,0,-7,-15,-19,-16,-10,-5,-1,
  6,17,26,28,26,23,19,11,-2,-15,-24,-28,-32,-32,-27,-20,-10,8,24,28,32,43,51,47,35,24,24,27,16,-3,-6,5,
  2,-16,-28,-26,-25,-37,-49,-53,-46,-38,-31,-24,-11,9,22,29,35,37,32,25,20,6,-13,-23,-25,-27,-32,-31,-21,-8,2,7,
  10,19,24,19,6,1,0,-5,-15,-20,-16,-8,-5,-2,6,17,26,27,24,22,20,11,-4,-15,-21,-29,-34,-32,-26,-20,-10,7,
  22,31,35,42,48,49,38,24,24,27,18,-2,-7,5,4,-14,-27,-26,-25,-36,-48,-52,-46,-37,-32,-25,-11,8,20,28,36,37,
  32,25,19,6,-12,-22,-25,-28,-31,-30,-22,-9,2,6,11,19,24,18,8,2,-1,-10,-22,-29,-25,-16,-8,-3,8,26,39,41,
  37,34,30,18,-3,-22,-34,-42,-50,-50,-41,-30,-15,9,32,43,50,62,75,74,56,38,36,42,29,-2,-10,6,7,-19,-40,-40,
  -37,-50,-71,-80,-70,-56,-48,-39,-18,9,29,42,51,53,48,40,29,10,-15,-31,-36,-39,-46,-48,-33,-12,1,6,15,27,34,28,
  14,3,-1,-7,-19,-28,-25,-15,-9,-3,7,22,36,40,36,32,30,19,-2,-20,-30,-39,-48,-48,-40,-32,-17,7,30,41,48,59,
  70,72,57,38,34,42,30,1,-11,6,9,-17,-41,-38,-34,-48,-69,-76,-67,-54,-47,-39,-20,8,28,37,48,54,48,37,28,13,
  -12,-29,-34,-38,-44,-44,-34,-16,-2,8,14,23,32,30,16,3,-1,-9,-26,-41,-38,-25,-13,-5,7,30,52,59,53,48,44,31,
  2,-27,-44,-55,-68,-69,-58,-47,-28,6,40,57,66,80,97,101,83,54,46,57,45,6,-14,5,13,-17,-48,-52,-48,-61,-86,-101,
  -93,-76,-63,-54,-31,4,32,48,62,70,64,51,40,19,-11,-34,-43,-50,-56,-56,-45,-25,-3,8,16,29,41,36,22,9,-1,-8,
  -18,-30,-33,-23,-12,-5,4,21,38,47,45,38,34,27,7,-18,-34,-41,-50,-55,-49,-38,-23,1,27,42,51,62,73,78,66,46,
  34,40,36,10,-11,-1,11,-7,-34,-41,-34,-42,-63,-78,-74,-60,-49,-45,-30,-2,22,34,44,53,51,42,34,20,-3,-23,-32,-36,
  -42,-45,-38,-22,-6,5,11,20,29,30,21,8,-1,-6,-17,-33,-40,-30,-15,-7,1,17,40,54,53,44,41,36,16,-15,-36,-44,
  -55,-66,-61,-46,-32,-11,21,47,57,66,82,92,83,59,42,46,48,21,-10,-8,13,4,-33,-50,-40,-43,-66,-88,-90,-75,-60,-54,
  -43,-15,19,37,48,59,61,54,44,29,6,-19,-34,-40,-46,-53,-49,-32,-14,-1,9,21,30,33,29,17,5,-3,-10,-19,-28,-27,
  -18,-7,-2,6,22,37,43,38,32,31,21,1,-20,-32,-39,-47,-50,-42,-32,-18,3,27,41,47,55,68,71,57,37,32,38,30,
  4,-11,3,11,-10,-34,-35,-30,-40,-60,-71,-65,-53,-45,-40,-24,1,20,32,43,48,44,38,30,16,-4,-20,-28,-33,-38,-40,-32,
  -19,-7,2,9,17,25,26,19,9,2,-4,-14,-27,-32,-28,-17,-9,0,12,29,45,50,43,37,34,21,-4,-26,-38,-48,-58,-57,
  -46,-35,-19,8,37,52,57,66,80,81,63,40,34,41,29,0,-12,3,11,-10,-34,-38,-34,-44,-68,-80,-76,-63,-54,-46,-28,-2,
  19,35,49,56,49,39,33,21,-2,-22,-29,-30,-34,-37,-34,-22,-7,0,2,9,17,18,11,6,1,-3,-6,-9,-11,-10,-6,-1,
  3,9,18,24,25,23,22,20,11,-5,-19,-24,-29,-37,-41,-33,-20,-7,8,24,37,45,54,58,55,43,28,20,21,16,-1,-10,
  0,11,1,-16,-21,-21,-29,-42,-53,-57,-53,-45,-35,-23,-7,7,17,29,38,34,23,18,13,3,-9,-15,-17,-16,-15,-12,-9,-6,
  -4,-2,-1,0,-1,-1,-1,0,0,1,2,3,2,1,1,4,7,8,9,13,15,17,17,13,1,-8,-12,-17,-31,-42,-37,-23,
  -11,-1,14,30,47,61,63,58,53,42,25,20,20,7,-12,-9,9,12,-6,-18,-20,-27,-39,-50,-60,-63,-58,-46,-30,-11,3,10,
  18,32,36,26,13,7,3,-2,-7,-8,-10,-11,-8,-4,-1,-2,-6,-8,-6,-6,-6,-6,-4,-3,1,5,7,5,5,6,6,3,
  1,1,3,6,4,3,5,6,1,-4,-4,-9,-20,-24,-17,-10,-9,-4,8,26,39,44,44,41,38,31,21,15,11,2,-9,-5,
  8,8,-6,-15,-17,-24,-35,-40,-41,-42,-42,-32,-16,0,7,8,9,15,18,11,5,2,0,-3,-3,2,4,1,-4,-5,-2,-3,
  -4,-6,-7,-6,-5,-3,-1,0,0,1,4,7,9,8,7,6,5,3,3,2,-3,-6,0,5,-1,-6,-4,-4,-11,-14,-9,-8,
  -11,-6,10,28,41,46,45,44,45,38,26,20,16,1,-12,-5,10,5,-10,-15,-18,-32,-44,-44,-42,-44,-42,-33,-20,-4,8,10,
  7,8,10,4,1,7,8,1,0,6,7,3,0,-1,-6,-11,-11,-7,-4,-1,-1,-1,-2,0,1,1,1,2,1,3,8,10,
  6,3,3,0,-5,-6,-3,-3,-7,-7,-2,0,-1,-3,-4,-6,-6,-1,7,17,27,31,30,32,36,31,19,13,12,2,-9,-4,
  7,5,-6,-10,-14,-25,-34,-33,-30,-29,-28,-22,-15,-6,3,5,4,4,3,-1,-3,4,8,6,4,6,6,1,-2,-2,-4,-7,
  -8,-6,-4,-1,2,2,1,0,0,-2,-3,0,4,6,7,9,8,5,3,2,-4,-9,-6,-5,-9,-9,-1,4,-1,-5,-5,-5,
  -5,-1,9,20,30,35,34,37,43,38,23,14,14,3,-10,-6,10,8,-8,-14,-15,-27,-41,-41,-35,-34,-34,-28,-17,-6,2,4,
  4,5,4,-1,-2,5,11,8,3,5,8,2,-4,-3,-2,-6,-11,-8,-3,-2,-1,1,3,1,-2,-3,-2,1,3,4,6,8,
  6,3,2,1,-3,-6,-5,-4,-7,-7,0,3,-1,-4,-3,-4,-5,-1,8,17,23,27,27,29,33,29,18,12,11,2,-8,-4,
  7,5,-5,-9,-12,-22,-31,-32,-28,-27,-25,-21,-14,-5,2,5,3,3,3,0,-3,2,8,7,4,5,6,2,-3,-3,-2,-6,
  -8,-6,-2,-1,0,1,2,0,-2,-2,-2,0,2,5,7,9,8,3,2,1,-3,-8,-6,-4,-7,-9,-1,4,0,-5,-4,-4,
  -5,-1,8,20,28,31,32,35,39,34,21,14,12,2,-9,-4,9,7,-6,-13,-15,-26,-37,-37,-32,-31,-31,-26,-16,-6,3,5,
  4,3,2,-1,-1,4,9,8,5,5,5,2,-1,-2,-5,-8,-9,-7,-3,-1,1,3,2,0,-2,-3,-1,1,2,3,6,7,
  5,3,3,1,-3,-6,-5,-4,-6,-7,-1,3,0,-4,-3,-3,-4,-2,6,15,22,24,24,26,30,27,17,11,10,3,-7,-4,
  6,6,-4,-9,-11,-20,-28,-29,-26,-25,-23,-19,-13,-5,2,4,2,2,3,0,-3,3,9,6,3,5,6,2,-2,-2,-3,-6,
  -7,-6,-3,-1,1,1,1,1,0,-3,-3,1,3,3,6,8,7,3,3,2,-2,-6,-6,-5,-8,-10,-3,3,2,-2,-2,-2,
  -4,-2,6,15,24,29,30,31,36,36,23,12,11,5,-7,-7,6,9,-3,-11,-13,-23,-35,-36,-31,-30,-29,-23,-16,-8,2,5,
  1,-1,1,-2,-3,4,12,10,5,6,7,2,-3,-3,-3,-6,-8,-5,-2,-1,-1,1,2,0,-1,0,-1,-1,0,2,3,5,
  6,4,2,3,2,-3,-6,-5,-6,-10,-7,1,3,0,0,1,-1,-2,3,10,17,21,23,24,28,30,24,14,10,7,-3,-8,
  1,9,1,-9,-11,-14,-24,-30,-27,-24,-23,-21,-16,-8,-1,2,-1,-2,0,-2,-3,2,9,10,5,5,6,3,-2,-3,-3,-4,
  -6,-5,-2,1,0,-1,-1,0,0,0,1,0,0,1,1,4,7,5,2,3,5,1,-5,-6,-5,-11,-15,-8,3,4,1,3,
  4,0,-1,6,15,22,27,27,31,37,36,25,16,12,3,-10,-8,7,10,-2,-11,-13,-23,-36,-38,-31,-28,-27,-22,-15,-8,-1,
  0,-4,-5,-3,-3,-2,6,15,13,6,4,6,1,-5,-4,-1,-4,-6,-3,1,0,-3,-3,-2,-2,-1,1,3,3,2,0,-1,
  2,4,3,1,2,4,2,-4,-4,-4,-9,-13,-8,1,3,2,5,5,1,0,5,12,16,21,22,25,29,30,22,13,10,2,
  -9,-8,6,9,-2,-9,-11,-19,-31,-30,-23,-21,-22,-17,-10,-4,-1,-2,-5,-6,-5,-4,0,8,12,9,5,3,1,-2,-3,-2,
  -2,-3,-3,-1,-1,1,1,-2,-3,-1,1,0,1,3,2,-2,-2,2,3,2,2,3,2,0,-3,-5,-5,-8,-11,-6,2,4,
  3,3,5,2,2,6,14,20,22,23,25,30,30,22,13,9,4,-6,-8,2,8,1,-7,-10,-15,-24,-28,-25,-22,-21,-21,-17,
  -10,-4,-2,-3,-3,-2,-3,-5,-3,5,7,3,1,4,4,0,-2,0,1,-2,-3,-1,1,1,2,2,0,-1,-1,-1,-2,-2,
  0,1,0,1,2,1,0,1,-1,-3,-4,-3,-4,-5,-2,3,3,1,1,2,1,2,5,9,13,15,16,15,16,18,15,9,
  6,5,0,-4,-1,4,3,-1,-4,-6,-11,-15,-16,-15,-15,-14,-12,-10,-7,-4,-2,-2,-2,-2,-2,-4,-3,0,2,2,1,3,
  3,2,2,2,1,1,0,0,-1,0,1,0,-1,-1,-1,0,0,0,0,0,1,0,0,0,0,0,-1,-1,-1,0,0,0,
  0,1,1,1,1,1,1,0,0,-1,-1,-1,-1,-1,-1,-1,0,0,1,1,1,2,2,2,1,1,1,1,1,0,0,0,
  0,-1,-1,-1,-1,-1,-2,-2,-2,-1,-1,-1,0,0,1,1,1,1,1,1,1,0,-1,-1,-1,-1,-1,-1,-1,0,0,0,
  0,1,1,1,0,0,0,0,-1,-1,-1,0,0,0,0,1,1,1,1,1,1,0,0,-1,-1,-1,-1,-1,-1,-1,0,0,
  1,1,1,2,2,2,1,1,1,1,1,0,0,0,0,-1,-1,-1,-1,-1,-2,-2,-2,-1,-1,-1,0,0,1,1,1,1,
  1,1,1,0,0,-1,-1,-1,-1,-1,-1,0,0,0,0,1,1,1,0,0,0,0,-1,-1,-1,-1,0,0,0,2,4,5,
  5,5,5,4,3,2,2,3,5,6,9,11,13,13,15,15,14,12,13,14,14,15,16,18,20,18,15,14,11,6,1,0,
  0,-4,-6,-2,0,-3,-4,-3,-6,-11,-12,-13,-16,-17,-15,-14,-12,-11,-12,-12,-11,-12,-16,-16,-14,-14,-13,-10,-7,-7,-4,-2,
  -2,-4,-3,-3,-4,-5,-4,-2,-2,1,2,3,4,4,4,4,3,3,2,3,4,5,6,8,9,9,11,11,9,9,10,10,
  11,13,14,14,15,16,13,9,7,5,2,0,-1,-4,-3,0,-1,-4,-4,-4,-7,-10,-11,-12,-13,-12,-10,-9,-7,-7,-8,-7,
  -7,-10,-12,-12,-12,-12,-11,-8,-6,-5,-2,-1,-1,-1,-2,-3,-3,-3,-3,-3,-1,0,2,3,5,5,4,5,5,4,5,7,
  7,8,11,13,11,11,12,11,9,10,11,13,15,17,20,22,23,19,16,15,11,3,0,2,0,-5,-2,2,0,-4,-5,-8,
  -13,-15,-17,-20,-21,-18,-15,-12,-10,-8,-8,-7,-8,-12,-15,-15,-15,-16,-14,-11,-9,-8,-4,-1,-3,-3,-1,-2,-4,-3,-2,-2,
  0,1,1,2,3,2,2,3,3,4,6,8,8,9,11,10,9,9,8,6,5,6,8,9,11,13,15,17,16,14,12,9,
  5,2,3,1,-3,-1,3,1,-3,-3,-3,-8,-12,-14,-15,-16,-16,-14,-12,-9,-8,-8,-6,-5,-7,-9,-8,-9,-11,-11,-8,-8,
  -7,-5,-4,-3,-2,-2,-2,-2,-1,-1,0,1,2,2,3,3,2,3,3,2,4,7,10,10,12,16,16,14,14,14,9,8,
  9,9,9,11,14,18,20,20,18,16,13,8,5,4,1,-2,1,4,1,-2,-1,-3,-10,-15,-15,-18,-22,-23,-19,-17,-15,-13,
  -12,-11,-9,-11,-13,-12,-12,-12,-10,-8,-7,-7,-6,-4,-4,-6,-6,-5,-4,-4,-2,1,1,3,4,3,3,3,2,1,1,2,
  4,6,7,9,11,12,12,12,11,9,8,7,8,8,9,10,12,13,11,10,9,7,4,3,3,1,1,3,3,1,1,0,
  -4,-8,-10,-12,-14,-15,-15,-13,-11,-11,-12,-10,-9,-10,-12,-11,-10,-10,-8,-6,-5,-4,-3,-1,-1,-2,-3,-3,-3,-4,-4,-2,
  -1,0,3,4,4,4,5,4,2,3,6,7,7,9,13,13,13,14,15,12,11,13,13,13,15,17,17,18,18,13,10,8,
  4,0,0,0,-1,0,5,5,2,2,0,-6,-11,-12,-15,-20,-20,-16,-14,-14,-13,-12,-12,-12,-14,-17,-17,-17,-16,-15,-11,-8,
  -6,-3,-1,-1,-1,-1,-3,-3,-3,-3,-2,0,0,1,1,2,3,2,2,3,4,6,7,7,10,11,10,10,10,8,7,8,
  9,9,10,12,14,15,15,13,11,9,5,1,0,-1,-3,-3,1,2,0,-1,0,-2,-6,-8,-10,-12,-13,-13,-10,-9,-9,-9,
  -8,-7,-8,-11,-11,-12,-12,-12,-10,-8,-8,-6,-4,-3,-3,-2,-2,-2,-1,0,0,1,1,3,4,3,2,3,3,3,4,6,
  8,9,12,14,14,15,14,12,11,10,11,12,14,14,16,19,20,17,14,13,9,4,3,3,-1,-4,0,3,-1,-4,-3,-6,
  -12,-13,-13,-17,-19,-15,-12,-12,-10,-10,-10,-10,-10,-14,-15,-14,-13,-13,-11,-8,-8,-8,-5,-5,-7,-6,-6,-6,-5,-2,0,1,
  2,3,4,4,3,3,2,2,3,5,5,6,9,11,10,11,11,9,7,8,8,8,9,11,12,14,15,14,11,9,7,3,
  1,1,-1,-2,1,2,1,-1,-1,-4,-8,-10,-12,-15,-15,-13,-12,-11,-9,-7,-7,-7,-6,-8,-10,-9,-10,-10,-8,-6,-6,-5,
  -2,-2,-3,-4,-3,-3,-4,-4,-2,-1,0,2,3,3,4,4,4,4,6,8,8,10,13,14,14,15,14,12,10,11,11,12,
  14,14,17,19,19,15,14,12,6,3,3,1,-3,-2,3,3,-1,-2,-2,-7,-11,-14,-16,-19,-19,-18,-16,-13,-12,-13,-11,-11,
  -12,-14,-14,-13,-12,-11,-9,-6,-6,-5,-3,-1,-3,-4,-4,-3,-2,-1,-1,0,1,1,0,1,2,1,0,2,5,5,6,10,
  11,10,11,12,10,8,8,9,9,10,11,12,14,15,13,10,9,7,3,1,2,-1,-2,1,3,0,-1,-1,-4,-7,-10,-11,
  -13,-15,-13,-11,-11,-10,-9,-8,-8,-9,-10,-11,-11,-10,-10,-9,-7,-5,-4,-3,-1,-1,-2,-2,-1,-1,-1,0,2,2,3,3,
  3,4,3,2,4,6,7,7,10,13,13,12,14,13,11,10,12,12,13,14,16,19,20,17,14,13,10,4,2,2,-2,-4,
  1,3,1,-2,-2,-4,-10,-14,-15,-18,-19,-18,-16,-14,-12,-11,-11,-10,-11,-14,-15,-14,-14,-14,-12,-8,-8,-6,-3,-3,-5,-4,
  -3,-3,-3,0,2,1,3,4,4,4,4,3,3,4,5,6,8,10,10,10,10,10,7,6,7,7,7,9,11,12,15,15,
  12,11,9,5,1,2,1,-2,-2,2,2,-1,-2,-1,-5,-9,-11,-12,-15,-15,-13,-12,-10,-9,-9,-9,-8,-8,-10,-11,-10,-10,
  -10,-8,-6,-6,-5,-2,-2,-3,-2,-2,-2,-1,0,0,1,2,3,3,4,4,4,7,10,9,11,15,15,14,15,15,12,10,
  11,12,12,13,15,16,18,18,16,13,11,6,2,1,1,-2,-3,3,4,-1,-3,-2,-6,-12,-14,-16,-19,-20,-17,-14,-13,-13,
  -12,-10,-11,-12,-14,-15,-14,-14,-13,-11,-8,-8,-6,-3,-2,-3,-3,-2,-2,-1,-1,0,0,1,2,3,2,2,3,6,8,9,
  12,13,13,12,11,8,4,3,5,3,4,9,16,18,17,21,25,22,12,5,8,12,0,-10,-3,7,0,-15,-14,-7,-13,-26,
  -33,-29,-23,-22,-17,-8,4,12,15,16,9,0,-8,-14,-26,-38,-35,-25,-20,-16,-2,16,26,28,26,24,21,11,-9,-27,-31,-34,
  -37,-37,-26,-4,18,27,31,43,51,42,24,11,4,-9,-20,-23,-19,-11,4,20,30,35,40,50,50,31,13,19,27,7,-18,-5,
  18,4,-25,-24,-12,-24,-47,-54,-46,-35,-30,-23,-9,10,21,23,22,13,-3,-12,-19,-39,-54,-46,-30,-27,-22,1,23,33,35,33,
  31,25,11,-7,-18,-23,-25,-27,-24,-17,-2,14,21,22,33,41,30,16,10,3,-9,-17,-20,-17,-8,3,14,23,28,34,40,37,
  20,10,18,20,-1,-13,5,16,-2,-19,-15,-11,-25,-40,-42,-35,-26,-19,-11,1,13,19,19,14,4,-7,-14,-21,-35,-40,-29,-18,
  -15,-9,7,21,24,22,20,20,13,2,-14,-24,-27,-28,-31,-30,-16,7,20,23,33,50,50,33,18,11,-2,-19,-29,-30,-22,-5,
  10,21,34,49,57,56,40,22,22,29,10,-19,-8,19,7,-25,-29,-16,-26,-51,-60,-51,-40,-28,-16,-1,16,29,32,26,11,-6,
  -15,-22,-41,-54,-43,-26,-21,-15,2,20,26,25,24,22,18,6,-6,-14,-17,-17,-20,-21,-14,2,13,14,21,37,41,27,16,11,
  0,-14,-23,-26,-23,-9,4,15,25,36,45,48,36,16,14,24,11,-15,-8,14,9,-15,-20,-14,-24,-40,-47,-44,-37,-24,-10,2,
  13,22,29,25,11,-5,-12,-17,-29,-39,-32,-17,-11,-9,3,14,18,17,16,12,8,3,-5,-14,-20,-21,-22,-24,-19,-2,13,15,
  26,49,53,36,24,18,3,-19,-35,-42,-32,-13,1,15,37,57,65,64,51,25,19,30,12,-22,-13,22,12,-23,-27,-18,-34,-57,
  -67,-65,-50,-28,-11,3,23,39,42,34,13,-12,-22,-25,-45,-58,-39,-18,-15,-9,11,20,19,18,17,14,7,1,-2,-5,-11,-13,
  -13,-15,-11,3,9,9,23,40,37,23,17,13,-3,-22,-32,-34,-25,-11,2,16,35,47,51,52,39,18,16,21,1,-20,-3,19,
  3,-22,-18,-14,-34,-53,-53,-47,-37,-19,-3,12,26,34,32,23,4,-13,-20,-25,-37,-40,-24,-9,-7,-3,10,15,10,8,8,5,
  2,0,-4,-10,-9,-9,-14,-19,-9,7,11,17,39,55,46,30,26,13,-15,-38,-49,-47,-30,-9,6,30,59,73,76,66,37,20,
  28,16,-20,-20,17,21,-14,-27,-21,-36,-63,-76,-76,-64,-36,-9,10,27,46,53,43,16,-12,-23,-27,-44,-57,-41,-14,-9,-7,9,
  20,11,5,9,6,-2,-2,1,0,-5,-6,-7,-11,-10,-1,5,7,21,39,40,25,20,16,-2,-26,-38,-40,-29,-13,0,17,43,
  59,60,57,40,17,17,22,-6,-24,5,25,-4,-25,-17,-22,-48,-62,-62,-55,-35,-12,4,19,36,42,36,21,-3,-19,-19,-28,-42,
  -37,-15,-5,-5,3,11,8,4,6,3,-2,-1,2,2,-4,-9,-8,-8,-13,-4,7,9,20,48,54,36,29,25,2,-29,-50,-57,
  -48,-28,-9,16,51,79,85,84,68,31,21,31,2,-34,-7,31,11,-27,-25,-25,-57,-83,-85,-81,-61,-23,5,24,46,56,52,37,
  5,-23,-29,-32,-50,-53,-25,-6,-11,-3,15,12,1,5,10,0,-7,1,5,-1,-6,-4,-6,-10,-6,4,5,6,26,43,34,20,
  20,16,-8,-30,-41,-41,-29,-15,-4,20,49,61,60,59,43,18,18,20,-10,-23,10,24,-7,-22,-13,-27,-53,-62,-63,-57,-35,-8,
  8,23,39,43,36,19,-3,-18,-19,-27,-41,-35,-14,-6,-8,2,12,7,4,7,3,-1,0,1,-2,-3,-3,-6,-10,-12,-9,3,
  11,12,27,52,50,30,24,21,-6,-36,-53,-58,-42,-20,-4,21,58,80,82,81,61,25,21,30,-3,-35,-1,34,4,-31,-24,-28,
  -61,-82,-81,-78,-55,-17,10,24,42,57,54,33,1,-20,-24,-31,-50,-50,-23,-11,-14,-3,13,15,10,8,8,4,2,2,-2,-3,
  -3,-5,-6,-7,-11,-5,7,11,8,23,42,34,18,16,11,-10,-32,-40,-40,-30,-14,1,22,47,59,61,57,37,15,18,16,-13,
  -20,11,20,-7,-20,-15,-27,-51,-61,-62,-53,-32,-8,7,22,37,43,36,18,-4,-15,-17,-27,-41,-34,-11,-7,-11,-2,9,10,10,
  7,2,3,7,3,-7,-6,-3,-5,-9,-10,-15,-8,12,14,6,26,56,50,24,20,19,-6,-36,-53,-58,-44,-17,-1,18,55,81,
  82,76,57,24,18,25,-6,-34,1,35,4,-28,-19,-25,-60,-81,-82,-77,-52,-16,3,20,45,58,51,33,4,-20,-22,-27,-51,-54,
  -22,-6,-15,-10,9,13,11,11,7,2,7,10,0,-8,-3,0,-5,-11,-10,-7,1,9,10,10,25,40,32,17,15,10,-9,-30,
  -39,-41,-30,-13,0,18,44,57,58,58,39,15,15,17,-9,-23,6,23,-3,-20,-13,-22,-48,-59,-60,-56,-36,-12,4,18,33,41,
  36,22,1,-13,-14,-21,-37,-35,-19,-10,-10,-7,3,8,10,11,7,2,7,9,0,-11,-8,-4,-9,-12,-11,-9,-4,8,16,13,
  20,43,50,32,19,17,4,-23,-45,-55,-48,-28,-10,8,40,69,78,78,68,36,17,25,11,-28,-23,25,25,-17,-25,-16,-40,-71,
  -80,-80,-66,-34,-8,10,32,50,52,45,21,-10,-18,-16,-35,-53,-39,-16,-16,-17,-3,5,8,14,17,8,5,12,10,-1,-8,-6,
  -4,-7,-11,-8,-5,-2,4,11,13,15,27,37,28,15,12,5,-13,-31,-40,-38,-24,-9,3,25,48,57,57,53,32,10,14,12,
  -16,-22,12,23,-5,-19,-10,-21,-48,-59,-57,-53,-36,-12,3,17,33,39,34,23,4,-11,-12,-18,-35,-34,-17,-12,-16,-7,3,4,
  6,11,12,9,7,6,5,0,-10,-12,-9,-12,-17,-8,-3,-7,3,22,21,16,35,49,35,17,14,5,-16,-37,-52,-51,-31,-12,
  2,28,61,75,77,73,47,13,15,19,-15,-32,7,31,2,-19,-12,-25,-57,-74,-77,-72,-52,-21,1,17,39,51,47,31,6,-9,
  -9,-21,-43,-45,-23,-18,-26,-18,0,4,4,10,17,16,18,16,8,1,-3,-8,-13,-11,-11,-11,-4,1,-1,7,19,16,11,26,
  37,23,8,9,3,-16,-30,-36,-35,-23,-5,7,25,48,57,55,49,29,8,9,9,-15,-22,10,24,0,-14,-7,-19,-44,-53,-56,
  -56,-39,-13,0,12,29,36,34,24,5,-7,-7,-13,-30,-31,-16,-13,-20,-14,-2,0,0,7,12,13,16,16,7,0,0,-7,-20,
  -22,-16,-13,-9,-3,0,6,20,27,20,20,37,42,21,4,7,-3,-29,-44,-47,-39,-19,1,18,42,69,75,70,55,25,9,17,
  5,-29,-18,23,24,-9,-16,-11,-31,-61,-72,-76,-66,-39,-12,2,18,41,49,43,22,1,-5,-6,-24,-41,-32,-18,-21,-25,-18,-7,
  -1,3,7,14,21,25,23,13,3,-2,-5,-13,-21,-18,-9,-5,-4,2,8,11,18,19,12,18,29,22,6,4,2,-12,-28,-35,
  -32,-22,-6,7,21,43,55,53,48,32,8,6,11,-10,-25,1,25,7,-12,-5,-10,-36,-50,-54,-55,-42,-21,-6,6,21,33,35,
  25,8,-1,0,-8,-26,-26,-14,-13,-18,-16,-12,-10,-1,6,5,10,19,23,17,8,2,-2,-9,-22,-30,-22,-12,-9,-2,5,9,
  14,25,26,14,19,36,33,10,2,3,-13,-33,-45,-44,-31,-9,9,27,52,70,72,66,45,14,3,11,-8,-34,-8,32,18,-12,
  -7,-5,-37,-63,-69,-71,-62,-34,-11,2,22,41,44,36,18,1,-2,-4,-24,-37,-23,-14,-24,-25,-14,-12,-12,2,11,8,17,33,
  29,14,8,1,-6,-12,-20,-22,-13,-6,-5,0,8,9,11,18,17,10,14,26,21,4,0,1,-13,-28,-33,-32,-20,-3,8,22,
  42,53,52,47,30,5,1,8,-9,-25,0,25,11,-7,-2,-6,-30,-48,-52,-54,-44,-22,-7,2,18,31,32,26,12,1,-2,-4,
  -18,-24,-14,-10,-18,-17,-11,-11,-10,-1,6,8,14,22,23,17,9,1,-8,-16,-27,-30,-22,-12,-9,-1,11,14,12,19,25,19,
  14,26,32,14,-2,-1,-7,-28,-40,-39,-34,-15,7,21,41,65,72,64,52,24,1,5,2,-28,-24,20,31,-1,-8,2,-18,-52,
  -66,-69,-65,-45,-22,-7,11,34,43,38,25,8,1,0,-12,-29,-25,-13,-15,-26,-22,-14,-14,-10,1,8,13,24,30,26,17,11,
  2,-8,-16,-21,-21,-17,-10,-5,1,7,10,11,14,17,13,9,18,22,10,-2,-2,-5,-19,-31,-31,-23,-9,5,16,33,49,52,
  49,38,16,-1,4,1,-22,-19,16,25,0,-5,4,-12,-38,-46,-51,-51,-35,-16,-7,6,22,30,29,20,7,2,2,-6,-20,-18,
  -9,-12,-19,-17,-12,-12,-9,-3,3,9,17,21,20,18,13,2,-10,-17,-24,-30,-29,-19,-9,-4,6,17,17,14,22,24,12,11,
  27,26,4,-3,0,-11,-30,-38,-37,-28,-7,12,25,48,68,68,60,45,14,-3,6,-5,-34,-16,28,27,-2,0,4,-23,-51,-61,
  -69,-64,-39,-19,-8,11,33,40,35,23,8,4,3,-13,-26,-18,-11,-20,-25,-20,-18,-17,-11,-6,0,13,25,26,23,22,18,7,
  -7,-14,-17,-18,-21,-20,-10,-1,3,8,12,13,15,18,14,8,13,19,10,-3,-4,-4,-15,-25,-29,-24,-8,6,13,27,47,53,
  47,38,20,1,0,1,-17,-22,8,25,8,-2,5,-5,-30,-42,-47,-49,-39,-20,-10,0,17,28,27,20,10,3,3,-2,-16,-19,
  -9,-8,-18,-19,-13,-14,-13,-7,-2,3,13,19,18,17,17,12,2,-9,-21,-24,-23,-25,-25,-13,2,6,10,19,19,17,23,21,
  5,8,23,18,-3,-8,-3,-11,-28,-34,-31,-16,4,15,29,52,64,61,54,36,4,-5,4,-11,-32,-7,32,25,0,2,3,-23,
  -48,-59,-66,-58,-37,-21,-9,9,26,32,30,17,5,8,7,-10,-19,-10,-8,-18,-26,-23,-21,-20,-16,-9,-2,8,22,28,24,22,
  23,17,3,-9,-16,-16,-17,-20,-19,-11,-1,6,9,14,16,16,18,18,8,3,12,13,-1,-9,-5,-7,-17,-23,-21,-15,1,14,
  21,33,48,48,40,28,7,-5,-1,-7,-25,-15,17,21,1,1,6,-11,-33,-40,-45,-45,-32,-18,-9,3,14,21,22,15,5,4,
  6,-3,-12,-8,-1,-8,-16,-15,-13,-16,-15,-10,-6,-1,9,17,19,18,17,16,10,0,-11,-18,-21,-24,-25,-23,-13,-1,6,11,
  19,22,20,20,23,14,5,10,16,4,-9,-6,-7,-18,-29,-30,-22,-5,12,22,38,56,59,51,39,14,-8,-5,-4,-25,-24,14,
  32,11,0,9,-4,-33,-48,-58,-61,-47,-26,-17,-6,14,28,29,22,11,5,8,3,-11,-12,-3,-4,-16,-20,-17,-19,-21,-17,-11,
  -4,8,16,19,24,26,21,15,9,-1,-7,-10,-15,-19,-16,-12,-11,-5,4,10,14,16,14,13,14,10,-1,-1,8,5,-5,-7,
  -4,-8,-15,-18,-18,-9,6,14,20,34,45,41,33,20,-1,-9,-2,-11,-25,-7,23,20,3,7,7,-13,-30,-38,-45,-42,-27,-16,
  -10,3,16,20,19,12,4,6,7,-4,-11,-2,2,-8,-12,-9,-12,-16,-12,-10,-10,-1,10,12,13,18,20,16,10,4,-2,-10,
  -17,-25,-29,-23,-18,-17,-8,7,14,17,22,23,16,15,16,6,-4,1,8,1,-9,-8,-5,-13,-23,-23,-14,0,12,23,38,52,
  54,47,36,13,-10,-11,-6,-23,-26,8,32,16,6,13,4,-25,-43,-51,-55,-45,-29,-18,-8,10,21,23,19,10,5,10,8,-6,
  -7,3,0,-12,-16,-17,-25,-26,-20,-18,-14,1,14,18,20,23,24,21,14,2,-3,-4,-9,-16,-19,-16,-13,-12,-8,-1,7,12,
  15,17,16,12,11,10,1,-5,1,5,-2,-8,-5,-3,-8,-13,-14,-8,4,13,17,26,38,39,31,23,6,-9,-5,-5,-20,-16,
  13,24,9,6,12,0,-19,-31,-38,-41,-33,-22,-17,-9,5,13,15,11,7,6,10,5,-4,-2,4,-1,-10,-13,-13,-16,-18,-15,
  -12,-8,0,8,12,14,16,17,15,10,5,1,-4,-10,-16,-20,-23,-22,-15,-10,-6,4,14,19,20,22,18,11,11,9,-2,-5,
  5,5,-7,-9,-3,-7,-15,-18,-16,-4,11,19,28,44,50,44,34,18,-8,-18,-9,-15,-30,-11,27,28,11,12,14,-7,-30,-43,
  -50,-49,-35,-24,-17,-4,10,17,16,11,4,7,12,4,-5,3,8,-2,-12,-13,-16,-22,-22,-20,-17,-8,4,11,14,18,19,20,
  17,12,6,3,1,-2,-7,-11,-13,-14,-13,-10,-8,-3,7,14,15,15,16,13,7,3,-1,-8,-8,0,-1,-7,-4,-1,-4,-8,
  -12,-9,1,11,15,21,33,36,28,22,10,-8,-13,-8,-15,-21,0,21,17,7,11,9,-9,-24,-30,-34,-32,-23,-16,-9,1,8,
  11,10,4,1,5,6,1,1,6,6,0,-4,-7,-12,-16,-17,-14,-10,-6,0,8,11,12,15,15,10,6,4,1,-4,-8,-10,
  -13,-18,-20,-17,-13,-10,-6,3,13,18,20,22,19,13,10,6,-3,-10,-5,0,-5,-11,-6,-3,-7,-13,-12,-5,8,17,24,37,
  46,42,36,26,2,-17,-12,-11,-29,-25,12,28,13,11,20,8,-15,-27,-38,-45,-36,-24,-21,-12,2,11,13,11,3,2,10,8,
  -4,-1,9,3,-8,-9,-10,-18,-20,-18,-19,-15,-4,2,4,10,17,18,16,14,12,10,5,-2,-4,-6,-10,-12,-13,-14,-12,-7,
  -3,-2,5,13,15,15,16,13,8,7,3,-5,-6,-1,-1,-8,-9,-4,-4,-7,-9,-7,1,12,18,22,30,35,29,22,11,-8,
  -15,-8,-12,-22,-8,17,18,7,8,10,-2,-17,-25,-31,-30,-22,-16,-13,-6,3,8,8,5,1,4,8,4,-1,4,7,2,-4,
  -5,-8,-13,-13,-14,-15,-12,-4,0,3,7,11,13,14,11,8,7,8,1,-6,-7,-10,-15,-18,-19,-17,-9,-3,0,8,17,21,
  20,21,17,10,7,8,-1,-9,-1,5,-6,-15,-9,-9,-17,-18,-14,-7,6,19,26,33,42,41,32,23,5,-11,-9,-6,-21,-20,
  7,22,9,4,11,5,-13,-25,-33,-40,-39,-29,-23,-16,-4,8,15,16,12,9,14,13,2,-3,3,4,-3,-6,-6,-10,-13,-15,
  -16,-16,-13,-7,-1,2,7,13,17,17,13,11,10,6,-1,-6,-7,-7,-10,-11,-10,-7,-5,-3,0,4,8,10,10,9,10,8,
  7,6,3,-1,-1,0,-6,-12,-11,-10,-13,-13,-9,-2,6,15,19,23,28,27,22,17,9,-2,-4,-2,-6,-11,-2,10,8,2,
  3,5,-3,-14,-20,-24,-27,-25,-22,-18,-11,-2,6,11,15,15,14,14,11,4,0,1,-1,-7,-7,-5,-6,-9,-9,-8,-10,-10,
  -6,-3,-3,0,5,9,9,9,8,7,3,-1,-4,-7,-10,-12,-11,-10,-7,-3,0,3,6,10,11,10,9,11,10,8,8,6,
  1,-1,0,-6,-14,-17,-14,-14,-15,-11,-4,7,16,23,26,30,33,28,21,15,7,-1,0,3,-5,-8,4,14,5,-3,1,1,
  -11,-21,-24,-28,-32,-29,-25,-21,-16,-6,3,10,13,13,16,19,15,7,3,4,-1,-8,-9,-8,-10,-11,-9,-8,-8,-6,-4,-2,
  0,2,4,7,7,6,5,4,3,1,-2,-4,-4,-4,-5,-5,-3,-1,1,1,3,5,6,6,6,7,6,4,4,4,1,-3,
  -3,-2,-5,-10,-10,-8,-7,-7,-4,2,6,12,17,20,20,19,18,15,9,3,-2,-1,0,-3,-5,1,7,4,0,-1,-2,-7,
  -12,-16,-20,-22,-20,-18,-17,-14,-7,-1,4,7,9,10,13,13,9,5,4,2,-1,-4,-5,-6,-6,-6,-5,-5,-4,-2,-1,1,
  1,2,3,3,3,3,1,0,0,0,-2,-2,-2,-2,-2,-2,-1,-1,-2,0,2,2,3,6,7,7,7,6,5,2,0,-4,
  -7,-8,-9,-13,-15,-12,-8,-7,-4,1,6,12,18,20,20,23,23,19,16,13,8,4,5,5,-1,-3,2,4,-1,-5,-5,-7,
  -11,-16,-19,-21,-23,-22,-20,-18,-14,-9,-3,2,7,8,10,12,13,9,6,4,2,0,-1,-3,-4,-4,-3,-3,-3,-4,-2,0,
  0,-1,1,4,4,1,1,2,0,-2,-3,-3,-3,-2,-1,-1,0,1,1,2,1,1,1,2,2,2,2,3,2,1,1,2,
  3,3,4,7,8,7,7,9,8,6,6,7,7,8,9,10,13,13,12,10,9,6,2,2,2,-1,-2,1,2,0,-2,-2,
  -3,-7,-9,-10,-11,-12,-10,-8,-7,-7,-7,-7,-6,-7,-9,-9,-8,-9,-10,-7,-6,-6,-6,-4,-3,-4,-4,-3,-2,-2,-2,-1,
  -1,-1,-1,0,0,-2,-2,-1,-1,-2,-1,0,0,0,1,1,1,1,1,1,1,0,1,3,2,2,3,3,3,3,3,2,
  4,6,7,7,10,13,12,11,12,11,7,6,7,8,9,11,14,16,18,17,15,13,9,3,1,1,-1,-4,-1,4,2,-2,
  -1,-2,-9,-13,-15,-18,-19,-16,-13,-12,-9,-7,-7,-7,-7,-10,-12,-11,-12,-12,-10,-7,-7,-6,-3,-2,-3,-3,-2,-3,-3,-3,
  -2,-2,-1,-1,0,0,-1,-1,-1,-1,-1,-1,0,1,1,1,1,1,1,1,1,1,1,1,2,1,1,2,2,2,3,3,
  3,5,7,7,7,8,9,9,8,8,8,7,7,7,8,8,8,9,11,10,9,9,8,5,2,2,2,-1,-2,1,2,0,
  -2,-2,-3,-7,-10,-11,-12,-13,-13,-11,-9,-7,-7,-6,-5,-6,-8,-9,-9,-10,-10,-9,-6,-5,-5,-3,-1,-1,-2,-2,-2,-2,
  -2,-1,-1,-1,-1,-1,0,-1,-2,-2,-1,-1,0,1,2,3,3,3,2,1,1,0,0,1,2,4,4,4,3,3,2,2,
  -1,-1,2,5,6,8,11,13,12,13,12,9,7,9,9,9,10,12,13,15,15,12,10,9,4,1,2,2,-2,-1,3,3,
  0,-1,-2,-7,-11,-12,-14,-17,-15,-14,-12,-10,-8,-9,-8,-7,-8,-11,-11,-11,-11,-11,-8,-7,-7,-6,-2,-2,-3,-2,0,-2,
  -2,-1,-2,-3,-1,0,-1,-1,0,1,0,-1,0,-1,-1,-1,-2,-2,-1,0,0,0,2,3,2,3,3,3,2,2,2,2,
  1,1,3,4,5,6,8,9,9,9,10,9,7,7,8,8,8,9,11,12,12,10,9,8,4,1,1,1,-1,-1,2,3,
  1,0,-1,-4,-7,-10,-12,-14,-15,-13,-10,-8,-7,-6,-4,-3,-5,-8,-8,-9,-9,-9,-8,-6,-4,-3,-2,-2,-3,-4,-5,-5,
  -6,-5,-4,-3,-2,0,1,1,1,0,0,0,0,-1,-1,0,0,0,-1,-1,0,0,0,2,2,3,4,5,4,4,4,4,
  2,2,4,5,5,8,11,11,11,12,11,9,9,10,9,10,12,13,15,16,16,13,11,8,3,0,1,1,-2,-1,4,4,
  2,1,-1,-5,-9,-11,-14,-17,-15,-13,-12,-11,-9,-9,-10,-9,-11,-14,-13,-12,-12,-11,-7,-6,-5,-3,-2,-3,-3,-3,-4,-4,
  -4,-4,-3,-3,-2,-1,0,0,-1,0,0,0,0,0,1,1,0,0,0,-1,-1,-1,0,0,1,2,3,4,3,4,4,3,
  2,3,5,5,5,7,9,8,8,8,8,6,7,8,9,10,12,13,14,14,13,10,9,7,2,1,2,1,-2,-1,2,1,
  -3,-3,-4,-7,-10,-10,-11,-13,-12,-10,-9,-8,-8,-7,-6,-7,-9,-9,-9,-10,-10,-9,-7,-6,-5,-4,-3,-2,-2,-2,-2,-2,
  -2,-2,-2,-2,-2,-1,-1,-1,-1,-1,0,0,0,0,1,1,1,2,1,0,1,2,1,1,2,3,2,3,3,3,3,3,
  3,5,7,8,8,11,11,11,11,12,10,8,9,10,10,11,12,12,14,15,14,10,10,8,3,1,2,0,-3,0,3,1,
  -1,-1,-3,-8,-10,-12,-15,-17,-16,-15,-12,-11,-10,-9,-8,-8,-10,-11,-10,-11,-11,-10,-8,-8,-6,-4,-4,-4,-4,-4,-3,-3,
  -3,-2,-1,-1,-1,0,0,-1,0,0,-1,-1,0,-1,-1,-1,-1,0,1,1,2,2,3,4,3,3,3,3,2,2,2,3,
  3,4,5,5,6,7,7,6,7,8,7,6,7,8,9,10,10,11,13,14,12,9,8,6,2,0,1,-2,-3,-1,2,0,
  -2,0,-2,-6,-8,-9,-12,-13,-12,-10,-10,-9,-8,-8,-7,-7,-9,-10,-9,-9,-9,-7,-5,-5,-4,-2,-2,-2,-3,-2,-3,-3,
  -3,-2,-3,-2,-2,-1,0,0,0,1,2,2,1,1,0,0,0,0,-1,0,1,2,2,2,3,3,2,2,2,2,2,2,
  2,5,6,8,9,11,12,12,12,11,9,8,9,9,9,11,12,14,16,16,13,11,11,7,2,1,2,-1,-2,1,3,-1,
  -4,-4,-7,-11,-13,-13,-16,-17,-15,-12,-11,-13,-11,-5,-3,-7,-12,-11,-6,-4,-5,-3,-4,-5,-5,-2,-3,-5,-3,0,-2,-7,
  -7,-4,-4,-5,-5,-7,-8,-7,-4,-2,-1,-2,0,2,2,1,0,1,3,5,6,5,3,5,8,10,8,4,1,5,6,1,
  -3,2,5,2,-2,-4,-4,-1,8,12,5,-3,2,15,19,14,11,17,22,14,6,12,18,14,16,18,-3,-23,-4,23,11,-16,
  -19,-14,-16,-12,-5,-13,-23,-18,-10,-13,-19,-17,-5,3,-5,-16,-11,-1,3,4,4,-4,-8,0,6,1,-6,-7,-5,-6,-7,-8,
  -8,-9,-8,-6,-8,-11,-9,-4,-4,-7,-6,-2,1,3,5,5,4,9,12,11,8,9,11,10,9,9,6,3,6,11,5,-10,
  -8,9,12,0,-5,-3,-1,6,20,18,1,0,18,30,20,11,21,36,28,11,11,19,24,32,31,-4,-33,-7,32,17,-22,-31,
  -25,-23,-15,-9,-24,-37,-28,-17,-22,-29,-22,-4,1,-15,-23,-7,6,4,2,0,-9,-9,6,12,0,-10,-3,2,-1,-8,-8,-7,
  -10,-9,-7,-9,-11,-6,-1,-2,-5,-2,-1,1,3,4,2,3,5,7,6,5,4,4,3,3,4,1,-4,1,9,2,-11,-7,
  3,5,3,2,-4,-7,8,22,14,3,7,20,25,19,17,27,33,21,13,19,20,20,29,18,-18,-22,15,24,-11,-30,-23,-19,
  -19,-14,-19,-31,-30,-20,-19,-24,-23,-10,-4,-16,-25,-10,6,2,-4,-1,-2,-1,9,12,1,-5,1,4,-1,-2,0,0,-4,-3,
  -2,-2,-3,-1,-2,-4,-3,0,2,1,-1,0,4,5,2,2,2,0,3,5,0,-4,0,0,-8,-8,3,0,-13,-13,-4,0,
  2,8,1,-11,3,32,30,11,13,31,39,32,28,42,48,32,22,26,25,31,43,21,-29,-23,26,26,-25,-43,-30,-26,-26,-23,
  -33,-46,-40,-30,-34,-39,-30,-16,-18,-34,-31,-2,11,-4,-11,-2,1,5,16,11,-3,1,15,12,5,7,10,6,2,2,5,7,
  3,-1,-1,1,1,3,1,-3,-4,-1,-1,-1,-1,-3,-7,-5,-2,-2,-8,-8,-5,-9,-14,-7,0,-8,-14,-8,-4,-3,8,11,
  -1,-4,18,32,24,18,25,32,33,32,37,42,36,26,26,25,24,33,30,-9,-27,8,27,-9,-37,-29,-21,-25,-23,-27,-40,-42,
  -35,-31,-32,-30,-22,-19,-28,-28,-6,7,-8,-15,-3,4,3,10,11,3,2,14,15,9,8,10,7,6,7,8,8,4,1,2,
  4,2,1,0,-3,-3,-2,-3,-3,-1,-5,-10,-9,-6,-5,-9,-12,-11,-10,-15,-14,-6,-6,-14,-12,-6,-7,2,16,10,-6,9,
  34,34,23,26,35,38,36,40,47,46,35,30,31,26,30,43,18,-28,-15,28,16,-32,-38,-23,-27,-32,-28,-39,-49,-45,-37,-38,
  -38,-30,-21,-26,-38,-24,2,1,-19,-15,2,6,5,11,10,3,9,17,15,10,12,11,9,7,9,11,8,2,3,4,3,0,
  3,1,-4,-2,0,-3,-4,-1,-2,-7,-7,-5,-4,-8,-10,-8,-7,-12,-13,-6,-3,-9,-8,-5,-5,-1,12,12,-2,1,21,29,
  21,17,24,30,29,29,34,35,29,24,24,19,20,32,23,-13,-18,14,21,-14,-32,-22,-18,-24,-23,-26,-35,-36,-29,-26,-29,-26,
  -19,-18,-28,-23,-4,2,-11,-12,-2,3,4,9,7,2,7,12,10,8,10,9,6,4,8,9,5,1,2,4,3,0,1,1,
  -1,-1,1,-3,-5,-4,-1,-3,-7,-10,-8,-6,-8,-12,-10,-9,-13,-15,-7,-2,-8,-10,-5,-5,-1,13,14,0,1,23,32,25,
  21,28,34,34,30,37,44,36,24,27,26,23,34,32,-7,-24,10,27,-10,-37,-27,-21,-28,-26,-28,-40,-43,-33,-30,-34,-32,-23,
  -21,-30,-31,-10,2,-10,-18,-5,5,5,6,8,4,6,13,14,9,9,11,10,7,6,9,9,4,1,3,6,3,0,0,1,
  -1,0,0,-1,-5,-3,-2,-3,-5,-6,-6,-6,-6,-8,-7,-6,-10,-11,-6,-2,-5,-7,-3,-3,-2,8,12,3,1,14,24,21,
  17,20,26,26,24,28,31,28,22,22,18,17,26,26,-3,-19,5,19,-5,-27,-21,-15,-21,-22,-21,-29,-31,-26,-24,-27,-24,-17,
  -17,-24,-24,-10,2,-6,-14,-7,4,4,4,7,3,3,9,12,8,5,8,8,4,5,9,7,1,1,4,4,3,2,0,-2,
  2,3,-1,-4,-1,-3,-6,-3,-1,-6,-9,-9,-6,-6,-8,-9,-8,-10,-13,-7,-2,-6,-8,-3,-4,-2,11,16,5,0,16,28,
  25,20,24,27,29,28,33,36,32,24,24,21,19,30,30,-4,-22,7,24,-7,-32,-23,-18,-24,-23,-24,-34,-36,-30,-28,-30,-27,
  -22,-20,-28,-27,-10,1,-10,-16,-5,4,2,5,8,3,2,9,13,9,8,8,7,6,8,9,7,3,2,3,5,3,2,1,
  -1,-2,2,1,-2,-2,-1,-3,-4,-2,-3,-5,-6,-6,-5,-6,-6,-6,-6,-9,-9,-3,-1,-5,-4,-2,-3,1,11,10,0,3,
  17,23,17,15,19,23,22,23,27,26,21,19,19,13,15,25,15,-12,-12,13,13,-14,-23,-16,-14,-17,-17,-22,-27,-25,-22,-21,
  -22,-20,-16,-17,-22,-17,-3,-1,-11,-11,-1,3,2,4,4,1,3,8,8,5,6,6,4,5,6,6,4,2,2,4,3,2,
  1,2,0,-1,1,1,-2,-2,-1,-5,-6,-2,-2,-6,-9,-7,-6,-7,-8,-6,-7,-9,-10,-4,-3,-5,-4,-1,-4,-2,12,15,
  4,1,16,25,22,19,22,25,26,25,30,31,25,20,22,17,16,26,22,-8,-16,9,16,-10,-26,-19,-16,-20,-19,-22,-30,-31,
  -25,-23,-27,-24,-17,-19,-27,-21,-4,-2,-13,-13,-2,2,1,4,4,1,3,10,9,6,6,7,6,6,7,8,5,3,2,5,
  5,2,1,2,1,-1,0,1,-1,-2,-1,-2,-4,-3,-2,-3,-5,-6,-5,-4,-5,-6,-5,-5,-7,-7,-2,-2,-4,-2,0,-2,
  2,10,9,1,5,16,18,14,15,19,19,18,19,23,22,18,16,15,11,14,20,10,-12,-7,13,7,-16,-19,-11,-12,-15,-15,
  -19,-23,-21,-18,-19,-18,-16,-15,-16,-18,-12,-2,-3,-11,-9,0,2,1,2,2,1,4,7,5,4,6,5,4,4,5,6,4,
  1,2,4,4,2,1,0,1,0,0,0,-1,-2,-2,-2,-4,-3,-2,-4,-6,-6,-5,-5,-6,-8,-6,-3,-7,-10,-4,-1,-4,
  -3,-1,-3,2,12,11,1,5,18,21,16,16,20,22,22,21,25,26,22,17,17,14,16,21,12,-11,-9,11,9,-15,-22,-14,
  -12,-16,-18,-22,-24,-24,-22,-22,-21,-19,-16,-17,-21,-14,-4,-3,-12,-10,-1,2,0,2,3,1,4,8,7,4,6,7,5,4,
  6,5,4,3,2,2,4,3,1,1,1,0,0,0,-1,-1,0,-2,-2,-2,-3,-2,-3,-3,-5,-4,-4,-4,-5,-3,-4,-6,
  -6,-1,-2,-2,-1,-1,-2,4,10,7,1,7,15,14,11,14,17,15,15,17,20,17,14,13,12,9,13,16,3,-11,-1,11,
  1,-15,-14,-9,-11,-13,-13,-18,-19,-17,-15,-16,-15,-13,-11,-14,-14,-8,-1,-4,-10,-6,1,2,1,2,2,1,4,6,4,3,
  4,4,3,4,5,4,2,2,3,3,2,1,1,0,0,2,0,-2,-1,0,-1,-1,-1,-3,-4,-2,-2,-3,-4,-5,-5,-5,
  -4,-3,-4,-8,-7,-1,0,-4,-2,1,-2,0,10,10,2,4,14,17,14,14,17,18,16,17,21,21,17,13,13,11,13,18,
  11,-8,-9,8,8,-11,-18,-12,-11,-14,-14,-16,-20,-21,-17,-17,-18,-16,-12,-14,-18,-13,-2,-1,-9,-10,-1,3,0,2,4,1,
  2,7,7,2,3,6,5,2,4,5,4,1,2,2,3,2,0,1,1,0,1,1,-1,-1,0,0,0,-1,-2,-3,-2,0,
  -2,-4,-4,-2,-3,-4,-3,-2,-4,-5,-2,0,-2,-2,-1,-1,1,6,8,2,2,8,13,11,9,11,13,13,12,13,16,14,
  10,10,8,8,12,10,-4,-9,4,9,-6,-14,-9,-7,-10,-10,-11,-16,-15,-12,-13,-13,-11,-10,-10,-11,-10,-3,-1,-6,-7,-1,
  2,0,1,2,1,2,5,4,2,3,4,3,2,3,3,2,1,1,2,2,1,0,0,1,1,1,0,-1,0,0,-1,-1,
  -1,-1,-2,-2,-1,-1,-2,-3,-3,-3,-3,-3,-3,-4,-4,-4,-2,-2,-2,-1,0,-1,-1,6,9,4,0,8,14,12,10,12,
  13,13,14,16,15,13,12,11,8,8,13,12,-2,-10,2,9,-3,-15,-12,-8,-10,-11,-12,-16,-16,-14,-13,-15,-13,-10,-10,-13,
  -12,-5,-1,-5,-8,-3,2,1,1,3,1,1,5,5,3,3,4,3,3,3,4,2,2,2,2,2,2,1,0,0,1,1,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,-1,-1,-1,-1,-1,0,0,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,0,1,1,1,0,0,1,1,1,1,0,-1,0,1,0,-1,
  -1,-1,-1,0,0,-1,-1,-1,0,0,-1,-1,0,0,0,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,1,1,0,0,1,1,1,0,1,1,1,0,0,1,1,1,1,0,-1,0,1,1,-1,-1,
  -1,-1,-1,0,-1,-1,-1,-1,-1,-1,-1,0,0,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,1,1,0,0,1,1,1,1,1,1,1,0,1,1,1,1,1,-1,-1,1,1,0,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,0,0,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,-1,0,0,
  0,0,0,0,0,1,1,0,0,1,2,1,1,2,2,1,1,1,1,1,2,1,-1,-1,1,1,-1,-2,-1,-1,-1,-1,
  -1,-2,-2,-1,-1,-2,-1,-1,-1,-1,-1,0,0,0,0,0,0,0,1,0,0,0,1,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,0,0,0,-1,0,0,0,0,0,
  0,0,1,1,1,1,1,1,1,1,1,2,1,1,1,1,1,1,1,0,-1,0,1,0,-1,-1,-1,-1,-1,-1,-2,-2,
  -1,-1,-1,-1,-1,-1,-1,-1,0,0,0,-1,0,0,0,0,0,0,0,1,1,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,-1,0,0,-1,0,0,0,0,1,0,0,0,
  1,1,1,1,1,1,1,2,2,2,1,1,1,1,1,2,1,-1,-1,1,1,-1,-1,-1,-1,-1,-1,-2,-2,-2,-1,-1,
  -1,-1,-1,-1,-1,-1,0,0,-1,-1,0,0,0,0,0,0,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,0,0,0,0,0,0,0,0,0,0,0,1,1,
  1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,-1,1,1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,-1,0,0,0,0,0,0,0,1,1,0,0,1,1,1,
  1,1,1,1,1,1,2,1,1,1,1,1,1,1,0,-1,0,1,0,-1,-1,-1,-1,-1,-1,-2,-2,-1,-1,-1,-1,-1,
  -1,-1,-1,0,0,0,-1,0,0,0,0,0,0,0,1,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,
  1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,-1,0,1,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,0,0,0,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,-1,0,0,0,0,0,0,0,0,1,0,0,1,1,
  1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,-1,0,1,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,0,0,0,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,1,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,
  0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,-1,0,1,0,-1,-1,-1,-1,-1,-1,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,0,0,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,0,1,1,0,0,0,0,0,-1,-1,0,0,-1,-1,
  -1,-1,-1,-1,-1,-1,-1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,0,0,0,-1,-1,-1,
  0,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,1,1,0,1,1,1,1,1,1,1,1,1,0,0,0,1,0,0,0,0,
  0,-1,-1,0,0,0,-1,-1,-1,-1,-1,-1,-1,-1,0,-1,-1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,1,1,1,1,1,1,1,1,1,1,1,1,0,0,1,
  0,0,0,0,0,0,-1,0,0,-1,-1,-1,-1,-1,-1,-1,-1,-1,0,-1,-1,-1,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,1,1,1,
  0,0,0,0,0,0,0,0,0,0,0,-1,0,0,0,0,0,-1,-1,0,-1,-1,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,0,0,0,
  1,0,1,1,1,1,0,0,0,0,0,0,0,0,0,0,0,-1,0,0,0,0,0,-1,-1,-1,-1,-1,-1,0,0,-1,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
  0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
};
static const size_t SPEECH_N = sizeof(speechPCM);
static i2s_chan_handle_t audioTX = nullptr;
bool audioReady = false, audioActive = false, ampOn = false;
bool micReady = false, micActive = false, micEcho = false, replayMode = false;
static i2s_chan_handle_t micRX = nullptr;
static const size_t MIC_SAMPLES = AUDIO_RATE * 5;
static int volumePercent=65;
static bool replyMode=false;
static int16_t* replyPCM=nullptr;
static size_t replySamples=0;
static int16_t* micPCM = nullptr;
size_t micCount = 0, micSkip = 0;
uint32_t micStarted = 0, micLastProgress = 0, micLastLog = 0;
int32_t micPeak = 0;
size_t audioCursor = 0;
uint32_t audioLastProgress = 0;

bool initAudio() {
  digitalWrite(AMP_SD, LOW);
  i2s_chan_config_t channel = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_0, I2S_ROLE_MASTER);
  channel.dma_desc_num = 4;
  channel.dma_frame_num = AUDIO_CHUNK;
  channel.auto_clear = true;  // transmit silence if the TX queue runs dry
  if (i2s_new_channel(&channel, &audioTX, nullptr) != ESP_OK) return false;
  i2s_std_config_t cfg = {};
  cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE);
  cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_16BIT, I2S_SLOT_MODE_STEREO);
  cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
  cfg.gpio_cfg.bclk = GPIO_NUM_15;
  cfg.gpio_cfg.ws = GPIO_NUM_16;
  cfg.gpio_cfg.dout = GPIO_NUM_17;
  cfg.gpio_cfg.din = I2S_GPIO_UNUSED;
  if (i2s_channel_init_std_mode(audioTX, &cfg) != ESP_OK) {
    i2s_del_channel(audioTX);
    audioTX = nullptr;
    return false;
  }
  return true;
}

void stopAudio() {
  demoListenPending = false;
  digitalWrite(AMP_SD, LOW);
  ampOn = false;
  if (audioActive) {
    if (i2s_channel_disable(audioTX) != ESP_OK) audioReady = false;
  }
  audioActive = false;
}

bool startAudio() {
  if (!audioReady || audioActive || micActive || running) return false;
  digitalWrite(AMP_SD, LOW);
  // Fill the TX DMA buffers with silence before starting clocks.
  static const int16_t silence[4 * AUDIO_CHUNK * 2] = {};
  size_t loaded = 0;
  if (i2s_channel_preload_data(audioTX, silence, sizeof(silence), &loaded) != ESP_OK) {
    Serial.println("I2S SILENCE PRELOAD FAILED");
    return false;
  }
  if (i2s_channel_enable(audioTX) != ESP_OK) {
    Serial.println("I2S ENABLE FAILED");
    return false;
  }
  audioActive = true;
  ampOn = false;
  audioCursor = 0;
  audioLastProgress = millis();
  Serial.println(replyMode ? "AI SPEAKING" : replayMode ? "PLAYING MIC RECORDING" : "LOCAL AUDIO TEST");
  return true;
}

void updateAudio() {
  if (!audioActive) return;
  if (millis() - audioLastProgress > 500) {
    stopAudio();
    if (demoActive) { demoActive = false; stopTest(); }
    Serial.println("AUDIO TIMEOUT");
    return;
  }
  static int16_t pcm[AUDIO_CHUNK * 2];
  const size_t count = replyMode ? replySamples : replayMode ? micCount : SPEECH_N;
  const size_t total = LEAD + count + TAIL;
  size_t n = total - audioCursor;
  if (n > AUDIO_CHUNK) n = AUDIO_CHUNK;
  for (size_t i = 0; i < n; ++i) {
    size_t pos = audioCursor + i;
    int16_t v = 0;
    if (pos >= LEAD && pos - LEAD < count) {
      v = replyMode ? replyPCM[pos-LEAD] : replayMode ? micPCM[pos - LEAD] / 2 : (int16_t)speechPCM[pos - LEAD] * 64;
      v = (int32_t)v * volumePercent / 100;
    }
    pcm[2*i] = pcm[2*i+1] = v;  // same audio on both I2S channels
  }
  size_t written = 0;
  esp_err_t err = i2s_channel_write(audioTX, pcm, n * 4, &written, 10);
  if ((err != ESP_OK && err != ESP_ERR_TIMEOUT) || written % 4 || written > n*4) {
    stopAudio();
    if (demoActive) { demoActive = false; stopTest(); }
    Serial.printf("I2S WRITE ERROR: %d\n", (int)err);
    return;
  }
  if (written) {
    audioCursor += written / 4;
    audioLastProgress = millis();
  }
  // Wait until old DMA contents have been displaced by leading silence.
  if (!ampOn && audioCursor >= AMP_ENABLE_AFTER) {
    digitalWrite(AMP_SD, HIGH);
    ampOn = true;
  }
  // Trailing silence exceeds DMA buffering, so the spoken words have drained.
  if (audioCursor >= total) {
    bool listenNext = demoListenPending;
    stopAudio();
    Serial.println("SPEECH COMPLETE");
    if (listenNext && !startMic(true)) Serial.println("DEMO MIC FAILED; try MIC");
  }
}

// INMP441: separate I2S1 RX, 32-bit stereo frames, left slot (L/R wired to GND).
// No simultaneous listening/playback/motor motion. Audio stays local in RAM.
bool initMic() {
  micPCM = (int16_t*)heap_caps_malloc(MIC_SAMPLES * sizeof(int16_t), MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
  if (!micPCM) micPCM = (int16_t*)heap_caps_malloc(MIC_SAMPLES * sizeof(int16_t), MALLOC_CAP_8BIT);
  if (!micPCM) return false;
  i2s_chan_config_t ch = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_1, I2S_ROLE_MASTER);
  ch.dma_desc_num = 4;
  ch.dma_frame_num = 256;
  if (i2s_new_channel(&ch, nullptr, &micRX) == ESP_OK) {
    i2s_std_config_t cfg = {};
    cfg.clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(AUDIO_RATE);
    cfg.slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT, I2S_SLOT_MODE_STEREO);
    cfg.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;
    cfg.gpio_cfg.mclk = I2S_GPIO_UNUSED;
    cfg.gpio_cfg.bclk = GPIO_NUM_5;
    cfg.gpio_cfg.ws = GPIO_NUM_6;
    cfg.gpio_cfg.din = GPIO_NUM_7;
    cfg.gpio_cfg.dout = I2S_GPIO_UNUSED;
    if (i2s_channel_init_std_mode(micRX, &cfg) == ESP_OK) return true;
    i2s_del_channel(micRX);
    micRX = nullptr;
  }
  heap_caps_free(micPCM); micPCM = nullptr;
  return false;
}
void stopMic() {
  if (micActive && i2s_channel_disable(micRX) != ESP_OK) micReady = false;
  micActive = false;
  digitalWrite(AMP_SD, LOW);
}
void quietMotors() {
  demoActive = false;
  if (running) { stopTest(); delay(150); }
  else allOff();
}
bool startMic(bool echo) {
  if (!micReady || micActive) return false;
  stopAudio(); quietMotors();
  digitalWrite(AMP_SD, LOW);
  micCount = 0; micSkip = AUDIO_RATE / 5; micPeak = 0;
  micEcho = echo;
  if (i2s_channel_enable(micRX) != ESP_OK) return false;
  micStarted = micLastProgress = micLastLog = millis();
  micActive = true;
  Serial.println("LISTENING: speak now (5 seconds). Speaker and motors OFF.");
  return true;
}
bool playRecording() {
  if (!micCount || micActive || audioActive) return false;
  quietMotors();
  replayMode = true;
  return startAudio();
}
void updateMic() {
  if (!micActive) return;
  static int32_t frames[256 * 2];
  size_t got = 0;
  esp_err_t err = i2s_channel_read(micRX, frames, sizeof(frames), &got, 20);
  if ((err != ESP_OK && err != ESP_ERR_TIMEOUT) || got % 8 || got > sizeof(frames)) {
    stopMic(); micCount = 0; Serial.printf("MIC READ ERROR: %d\n", (int)err); return;
  }
  if (got) micLastProgress = millis();
  for (size_t i=0; i<got/8 && micCount<MIC_SAMPLES; ++i) {
    if (micSkip) { --micSkip; continue; }
    // 24-bit mic data in high bits of 32-bit frame. Moderate digital gain x4.
    int32_t v = frames[2*i] / 16384;
    if (v > 32767) v = 32767;
    if (v < -32768) v = -32768;
    micPCM[micCount++] = (int16_t)v;
    int32_t a = v < 0 ? -v : v;
    if (a > micPeak) micPeak = a;
  }
  if (millis() - micLastLog >= 500) {
    Serial.printf("MIC peak=%ld | samples=%u\n", (long)micPeak, (unsigned)micCount);
    micPeak = 0; micLastLog = millis();
  }
  if (micCount == MIC_SAMPLES) {
    bool echo = micEcho;
    stopMic();
    Serial.printf("RECORDED %u samples\n", (unsigned)micCount);
    if (echo && !playRecording()) Serial.println("PLAY FAILED; try PLAY");
  } else if (millis() - micLastProgress > 500 || millis() - micStarted > 7000) {
    stopMic(); micCount = 0; Serial.println("MIC TIMEOUT");
  }
}

// V16: independent diagnostics. No NVS writes; no controller motor authority.
// No controller motor authority; camera is a separate sketch.
bool bleInitialized = false;
bool diagnosticIdle() {
  if (running || micActive || audioActive || demoActive || demoListenPending) {
    Serial.println("BUSY: STOP first"); return false;
  }
  allOff();
  return true;
}
void diagWifi() {
  if (!diagnosticIdle()) return;
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WIFI CONNECTED | IP %s\n", WiFi.localIP().toString().c_str()); return;
  }
  if (!BMO_WIFI_SSID[0]) { Serial.println("Set local SSID/password at the top of the sketch; do not share it."); return; }
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin(BMO_WIFI_SSID, BMO_WIFI_PASSWORD);
  uint32_t since = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - since < 15000) delay(100);
  if (WiFi.status() != WL_CONNECTED) { Serial.println("WIFI TIMEOUT"); return; }
  Serial.printf("WIFI CONNECTED | IP %s\n", WiFi.localIP().toString().c_str());
  configTime(0, 0, "pool.ntp.org", "time.google.com");
}
void diagHealth() {
  if (!diagnosticIdle()) return;
  if (WiFi.status() != WL_CONNECTED) { Serial.println("Run WIFI first"); return; }
  configTime(0, 0, "pool.ntp.org", "time.google.com");
  uint32_t since = millis();
  while (time(nullptr) < 1700000000 && millis()-since < 10000) delay(100);
  if (time(nullptr) < 1700000000) { Serial.println("NTP TIMEOUT: TLS cannot validate time"); return; }
  WiFiClientSecure tls;
  tls.setCACert(BMO_ROOTS);
  tls.setHandshakeTimeout(8);
  HTTPClient http;
  http.setConnectTimeout(5000); http.setTimeout(7000);
  if (!http.begin(tls, "https://robot-gateway.vercel.app/healthz")) {
    Serial.println("HTTPS INIT FAILED"); return;
  }
  int status = http.GET();
  Serial.printf("GATEWAY HTTP %d\n", status);
  if (status == 200) Serial.println("GATEWAY REACHABLE (health endpoint)");
  else if (status < 0) Serial.println(http.errorToString(status));
  http.end();
}
void diagPads() {
  if (!diagnosticIdle()) return;
  if (!bleInitialized) { NimBLEDevice::init("BMO-V18"); bleInitialized = true; }
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setActiveScan(true);
  scan->setMaxResults(40);
  Serial.println("BLE scan 8s: hold Xbox pair button until fast blinking");
  NimBLEScanResults results = scan->getResults(8000, false);
  int candidates = 0;
  for (int i = 0; i < results.getCount(); ++i) {
    const NimBLEAdvertisedDevice* dev = results.getDevice(i);
    if (!dev) continue;
    String name(dev->getName().c_str());
    String lower = name; lower.toLowerCase();
    bool xbox = lower.indexOf("xbox") >= 0;
    bool hid = dev->isAdvertisingService(NimBLEUUID((uint16_t)0x1812));
    if (xbox || hid) {
      ++candidates;
      Serial.printf("%s | %s | RSSI %d | %s\n", name.length()?name.c_str():"(unnamed)",
        dev->getAddress().toString().c_str(), dev->getRSSI(), xbox?"Xbox name":"HID candidate");
    }
  }
  Serial.printf("BLE scan done | devices=%d | candidates=%d | NOT PAIRED\n", results.getCount(), candidates);
  scan->clearResults();
}


#include "BMO_Network.h"
#include "Controller.h"
#include "Games.h"
#include "Interface.h"

void setup(){
 for(int p:kOffPins){pinMode(p,OUTPUT);digitalWrite(p,LOW);}
 for(int p:buttonPins)pinMode(p,INPUT_PULLUP);
 Serial.begin(115200); delay(300);
 int attached=0;for(int p:motorPins){if(!ledcAttach(p,20000,8))break;attached++;ledcWrite(p,0);}
 pwmReady=attached==4;if(!pwmReady){for(int i=0;i<attached;i++)ledcDetach(motorPins[i]);for(int p:motorPins){pinMode(p,OUTPUT);digitalWrite(p,LOW);}}
 if(pwmReady)motorTaskReady=xTaskCreate(motorTask,"BMO-motor-safety",3072,nullptr,4,nullptr)==pdPASS;
 screenReady=tft.init();tft.setRotation(ROTATION);palette();
 audioReady=initAudio();micReady=initMic();rangeReady=initRange();
 netResults=xQueueCreate(1,sizeof(NetResult*));loadStats();loadPads();loadSettings();
 if(BMO_WIFI_SSID[0]){WiFi.persistent(false);WiFi.mode(WIFI_STA);WiFi.begin(BMO_WIFI_SSID,BMO_WIFI_PASSWORD);WiFi.setAutoReconnect(true);configTime(0,0,"pool.ntp.org","time.google.com");}
 Serial.printf("BMO V18 boot MUTED: screen=%d mic=%d audio=%d range=%d pwm=%d motorSafety=%d\n",screenReady,micReady,audioReady,rangeReady,pwmReady,motorTaskReady);
 uiMessage="Ready - boot muted";drawInterface();
}
void loop(){
 pollButtons();readSerial();handleNetwork();
 if(audioActive||micActive){rangePaused=true;rangeValid=false;rangeBlocked=true;}else{if(rangePaused){rangePaused=false;discardRange=true;}updateRange();}
 bool wasMic=micActive;updateMic();
 if(wasMic&&!micActive&&voiceCapture){voiceCapture=false;if(micCount==MIC_SAMPLES&&!muted){if(!startNet(micCount,"",false)){uiMessage="AI busy or rate limited";screenDirty=true;}}else{uiMessage="Recording failed";screenDirty=true;}}
 bool wasAudio=audioActive;updateAudio();if(wasAudio&&!audioActive){if(replyPCM){heap_caps_free(replyPCM);replyPCM=nullptr;replySamples=0;}replyMode=false;screenDirty=true;prevFace=-1;}
 if(!audioActive&&!micActive)pollPads();
 updateDrive();
 if(!audioActive&&!micActive){if(game>=0)drawGame();else drawInterface();}
 // Reconnect known pads only while idle on home; never block during drive/recording/game.
 if(page==1&&game<0&&!netBusy&&!micActive&&!audioActive&&millis()-lastPadRetry>15000){lastPadRetry=millis();for(int i=0;i<2;i++)if(padAddress[i].length()&&(!padClient[i]||!padClient[i]->isConnected())){pairPad(i,true);break;}}
 pollButtons();delay(1);
}
