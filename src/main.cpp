#include <Arduino.h>

// Arduino-ESP32 2.0.17 calls the weak btInUse() hook in initArduino(),
// BEFORE setup(). Without a strong override it permanently releases BTDM
// controller memory, causing esp_bt_controller_init() to fail 0x103.
// Keep C linkage: the ESP32 Arduino core implementation is compiled as C.
extern "C" bool btInUse() { return true; }
#include <cmath>
#include <vector>
#include <algorithm>
#include <time.h>
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <esp_wifi.h>
#include <WiFi.h>
#include "WifiConnectionState.h"
#include "BluetoothLink.h"
#include "MathLayout.h"
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>
#include <Preferences.h>
#include <ArduinoJson.h>

static const char ROOTS[] = R"PEM(-----BEGIN CERTIFICATE-----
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
MIICPzCCAcWgAwIBAgIQBVVWvPJepDU1w6QP1atFcjAKBggqhkjOPQQDAzBhMQsw
CQYDVQQGEwJVUzEVMBMGA1UEChMMRGlnaUNlcnQgSW5jMRkwFwYDVQQLExB3d3cu
ZGlnaWNlcnQuY29tMSAwHgYDVQQDExdEaWdpQ2VydCBHbG9iYWwgUm9vdCBHMzAe
Fw0xMzA4MDExMjAwMDBaFw0zODAxMTUxMjAwMDBaMGExCzAJBgNVBAYTAlVTMRUw
EwYDVQQKEwxEaWdpQ2VydCBJbmMxGTAXBgNVBAsTEHd3dy5kaWdpY2VydC5jb20x
IDAeBgNVBAMTF0RpZ2lDZXJ0IEdsb2JhbCBSb290IEczMHYwEAYHKoZIzj0CAQYF
K4EEACIDYgAE3afZu4q4C/sLfyHS8L6+c/MzXRq8NOrexpu80JX28MzQC7phW1FG
fp4tn+6OYwwX7Adw9c+ELkCDnOg/QW07rdOkFFk2eJ0DQ+4QE2xy3q6Ip6FrtUPO
Z9wj/wMco+I+o0IwQDAPBgNVHRMBAf8EBTADAQH/MA4GA1UdDwEB/wQEAwIBhjAd
BgNVHQ4EFgQUs9tIpPmhxdiuNkHMEWNpYim8S8YwCgYIKoZIzj0EAwMDaAAwZQIx
AK288mw/EkrRLTnDCgmXc/SINoyIJ7vmiI1Qhadj+Z4y3maTD/HMsQmP3Wyr+mt/
oAIwOWZbwmSNuJ5Q3KjVSaLtx9zRSX8XAbjIho9OjIgrqJqpisXRAL34VOKa5Vt8
sycX
-----END CERTIFICATE-----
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
MIIDQTCCAimgAwIBAgITBmyfz5m/jAo54vB4ikPmljZbyjANBgkqhkiG9w0BAQsF
ADA5MQswCQYDVQQGEwJVUzEPMA0GA1UEChMGQW1hem9uMRkwFwYDVQQDExBBbWF6
b24gUm9vdCBDQSAxMB4XDTE1MDUyNjAwMDAwMFoXDTM4MDExNzAwMDAwMFowOTEL
MAkGA1UEBhMCVVMxDzANBgNVBAoTBkFtYXpvbjEZMBcGA1UEAxMQQW1hem9uIFJv
b3QgQ0EgMTCCASIwDQYJKoZIhvcNAQEBBQADggEPADCCAQoCggEBALJ4gHHKeNXj
ca9HgFB0fW7Y14h29Jlo91ghYPl0hAEvrAIthtOgQ3pOsqTQNroBvo3bSMgHFzZM
9O6II8c+6zf1tRn4SWiw3te5djgdYZ6k/oI2peVKVuRF4fn9tBb6dNqcmzU5L/qw
IFAGbHrQgLKm+a/sRxmPUDgH3KKHOVj4utWp+UhnMJbulHheb4mjUcAwhmahRWa6
VOujw5H5SNz/0egwLX0tdHA114gk957EWW67c4cX8jJGKLhD+rcdqsq08p8kDi1L
93FcXmn/6pUCyziKrlA4b9v7LWIbxcceVOF34GfID5yHI9Y/QCB/IIDEgEw+OyQm
jgSubJrIqg0CAwEAAaNCMEAwDwYDVR0TAQH/BAUwAwEB/zAOBgNVHQ8BAf8EBAMC
AYYwHQYDVR0OBBYEFIQYzIU07LwMlJQuCFmcx7IQTgoIMA0GCSqGSIb3DQEBCwUA
A4IBAQCY8jdaQZChGsV2USggNiMOruYou6r4lK5IpDB/G/wkjUu0yKGX9rbxenDI
U5PMCCjjmCXPI6T53iHTfIUJrU6adTrCC2qJeHZERxhlbI1Bjjt/msv0tadQ1wUs
N+gDS63pYaACbvXy8MWy7Vu33PqUXHeeE6V/Uq2V8viTO96LXFvKWlJbYK8U90vv
o/ufQJVtMVT8QtPHRh8jrdkPSHCa2XV4cdFyQzR1bldZwgJcJmApzyMZFo6IQ6XU
5MsI+yMRQ+hDKXJioaldXgjUkK642M4UwtBV8ob2xJNDd2ZhwLnoQdeXeGADbkpy
rqXRfboQnoZsG4q5WTP468SQvvG5
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIIFWjCCA0KgAwIBAgISEdK7udcjGJ5AXwqdLdDfJWfRMA0GCSqGSIb3DQEBDAUA
MEYxCzAJBgNVBAYTAkJFMRkwFwYDVQQKExBHbG9iYWxTaWduIG52LXNhMRwwGgYD
VQQDExNHbG9iYWxTaWduIFJvb3QgUjQ2MB4XDTE5MDMyMDAwMDAwMFoXDTQ2MDMy
MDAwMDAwMFowRjELMAkGA1UEBhMCQkUxGTAXBgNVBAoTEEdsb2JhbFNpZ24gbnYt
c2ExHDAaBgNVBAMTE0dsb2JhbFNpZ24gUm9vdCBSNDYwggIiMA0GCSqGSIb3DQEB
AQUAA4ICDwAwggIKAoICAQCsrHQy6LNl5brtQyYdpokNRbopiLKkHWPd08EsCVeJ
OaFV6Wc0dwxu5FUdUiXSE2te4R2pt32JMl8Nnp8semNgQB+msLZ4j5lUlghYruQG
vGIFAha/r6gjA7aUD7xubMLL1aa7DOn2wQL7Id5m3RerdELv8HQvJfTqa1VbkNud
316HCkD7rRlr+/fKYIje2sGP1q7Vf9Q8g+7XFkyDRTNrJ9CG0Bwta/OrffGFqfUo
0q3v84RLHIf8E6M6cqJaESvWJ3En7YEtbWaBkoe0G1h6zD8K+kZPTXhc+CtI4wSE
y132tGqzZfxCnlEmIyDLPRT5ge1lFgBPGmSXZgjPjHvjK8Cd+RTyG/FWaha/LIWF
zXg4mutCagI0GIMXTpRW+LaCtfOW3T3zvn8gdz57GSNrLNRyc0NXfeD412lPFzYE
+cCQYDdF3uYM2HSNrpyibXRdQr4G9dlkbgIQrImwTDsHTUB+JMWKmIJ5jqSngiCN
I/onccnfxkF0oE32kRbcRoxfKWMxWXEM2G/CtjJ9++ZdU6Z+Ffy7dXxd7Pj2Fxzs
x2sZy/N78CsHpdlseVR2bJ0cpm4O6XkMqCNqo98bMDGfsVR7/mrLZqrcZdCinkqa
ByFrgY/bxFn63iLABJzjqls2k+g9vXqhnQt2sQvHnf3PmKgGwvgqo6GDoLclcqUC
4wIDAQABo0IwQDAOBgNVHQ8BAf8EBAMCAYYwDwYDVR0TAQH/BAUwAwEB/zAdBgNV
HQ4EFgQUA1yrc4GHqMywptWU4jaWSf8FmSwwDQYJKoZIhvcNAQEMBQADggIBAHx4
7PYCLLtbfpIrXTncvtgdokIzTfnvpCo7RGkerNlFo048p9gkUbJUHJNOxO97k4Vg
JuoJSOD1u8fpaNK7ajFxzHmuEajwmf3lH7wvqMxX63bEIaZHU1VNaL8FpO7XJqti
2kM3S+LGteWygxk6x9PbTZ4IevPuzz5i+6zoYMzRx6Fcg0XERczzF2sUyQQCPtIk
pnnpHs6i58FZFZ8d4kuaPp92CC1r2LpXFNqD6v6MVenQTqnMdzGxRBF6XLE+0xRF
FRhiJBPSy03OXIPBNvIQtQ6IbbjhVp+J3pZmOUdkLG5NrmJ7v2B0GbhWrJKsFjLt
rWhV/pi60zTe9Mlhww6G9kuEYO4Ne7UyWHmRVSyBQ7N0H3qqJZ4d16GLuc1CLgSk
ZoNNiTW2bKg2SnkheCLQQrzRQDGQob4Ez8pn7fXwgNNgyYMqIgXQBztSvwyeqiv5
u+YfjyW6hY0XHgL+XVAEV8/+LbzvXMAaq7afJMbfc2hIkCwU9D9SGuTSyxTDYWnP
4vkYxboznxSjBF25cfe1lNj2M8FawTSLfJvdkzrnE6JwYZ+vj+vYxXX4M2bUdGc6
N3ec592kD3ZDZopD8p/7DEJ4Y9HiD2971KE9dJeFt0g5QdYg/NA6s/rob8SKunE3
vouXsXgxT7PntgMTzlSdriVZzH81Xwj3QEUxeCp6
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICCzCCAZGgAwIBAgISEdK7ujNu1LzmJGjFDYQdmOhDMAoGCCqGSM49BAMDMEYx
CzAJBgNVBAYTAkJFMRkwFwYDVQQKExBHbG9iYWxTaWduIG52LXNhMRwwGgYDVQQD
ExNHbG9iYWxTaWduIFJvb3QgRTQ2MB4XDTE5MDMyMDAwMDAwMFoXDTQ2MDMyMDAw
MDAwMFowRjELMAkGA1UEBhMCQkUxGTAXBgNVBAoTEEdsb2JhbFNpZ24gbnYtc2Ex
HDAaBgNVBAMTE0dsb2JhbFNpZ24gUm9vdCBFNDYwdjAQBgcqhkjOPQIBBgUrgQQA
IgNiAAScDrHPt+ieUnd1NPqlRqetMhkytAepJ8qUuwzSChDH2omwlwxwEwkBjtjq
R+q+soArzfwoDdusvKSGN+1wCAB16pMLey5SnCNoIwZD7JIvU4Tb+0cUB+hflGdd
yXqBPCCjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1Ud
DgQWBBQxCpCPtsad0kRLgLWi5h+xEk8blTAKBggqhkjOPQQDAwNoADBlAjEA31SQ
7Zvvi5QCkxeCmb6zniz2C5GMn0oUsfZkvLtoURMMA/cVi4RguYv/Uo7njLwcAjA8
+RHUjE7AwWHCFUyqqx0LMV87HOIAl0Qx5v5zli/altP+CAezNIm8BZ/3Hobui3A=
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
MIICCTCCAY6gAwIBAgINAgPluILrIPglJ209ZjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjMwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjMwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AAQfTzOHMymKoYTey8chWEGJ6ladK0uFxh1MJ7x/JlFyb+Kf1qPKzEUURout736G
jOyxfi//qXGdGIRFBEFVbivqJn+7kAHjSxm65FSWRQmx1WyRRK2EE46ajA2ADDL2
4CejQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBTB8Sa6oC2uhYHP0/EqEr24Cmf9vDAKBggqhkjOPQQDAwNpADBmAjEA9uEglRR7
VKOQFhG/hMjqb2sXnh5GmCCbn9MN2azTL818+FsuVbu/3ZL3pAzcMeGiAjEA/Jdm
ZuVDFhOD3cffL74UOO0BzrEXGhF16b0DjyZ+hOXJYKaV11RZt+cRLInUue4X
-----END CERTIFICATE-----
-----BEGIN CERTIFICATE-----
MIICCTCCAY6gAwIBAgINAgPlwGjvYxqccpBQUjAKBggqhkjOPQQDAzBHMQswCQYD
VQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2VzIExMQzEUMBIG
A1UEAxMLR1RTIFJvb3QgUjQwHhcNMTYwNjIyMDAwMDAwWhcNMzYwNjIyMDAwMDAw
WjBHMQswCQYDVQQGEwJVUzEiMCAGA1UEChMZR29vZ2xlIFRydXN0IFNlcnZpY2Vz
IExMQzEUMBIGA1UEAxMLR1RTIFJvb3QgUjQwdjAQBgcqhkjOPQIBBgUrgQQAIgNi
AATzdHOnaItgrkO4NcWBMHtLSZ37wWHO5t5GvWvVYRg1rkDdc/eJkTBa6zzuhXyi
QHY7qca4R9gq55KRanPpsXI5nymfopjTX15YhmUPoYRlBtHci8nHc8iMai/lxKvR
HYqjQjBAMA4GA1UdDwEB/wQEAwIBhjAPBgNVHRMBAf8EBTADAQH/MB0GA1UdDgQW
BBSATNbrdP9JNqPV2Py1PsVq8JQdjDAKBggqhkjOPQQDAwNpADBmAjEA6ED/g94D
9J+uHXqnLrmvT/aDHQ4thQEd0dlq7A/Cr8deVl5c1RxYIigL9zC2L7F8AjEA8GE8
p/SgguMh1YQdc4acLa/KNJvxn7kjNuK8YAOdgLOaVsjh4rsUecrNIdSUtUlD
-----END CERTIFICATE-----
)PEM";
// The phone protocol deliberately uses HTTP on the hotspot's private LAN.
// TLS is still verified for the legacy direct-to-API mode.
constexpr char VERSION[] = "0.6.0";
// Requested fixed phone-hotspot password. Public in repo and firmware.
constexpr char HOTSPOT_PASSWORD[] = "987456654123";
// Buffer two blocks ahead: the previous 320-sample capture loop emptied
// M5Unified's recording queue every 20 ms, repeatedly resetting its filters.
constexpr size_t RATE = 16000, LIMIT = RATE * 30, CHUNK = 1024, HEADROOM = 1024;
constexpr size_t MAX_REPLY = 16384, MAX_SETUP_HEADERS = 1536, MAX_SETUP_BODY = 1536;
constexpr uint32_t HEALTH_INTERVAL_MS = 10000, INBOX_INTERVAL_MS = 2000;
constexpr uint16_t BG = 0x0841, MUTED = 0x94B2, LINE = 0x3186;
constexpr uint16_t UI_BLUE = 0x2DDA, UI_RED = 0xFA49, UI_GREEN = 0x65CA;

M5Canvas ui(&M5.Display);
Preferences prefs;
WiFiServer setupServer(80);
WiFiClient setupClient;
String setupHeaders, setupBody, setupMethod, setupPath;
int setupContentLength = -1;
uint32_t setupClientStarted = 0, leaveSetupAt = 0;
bool setupHeadersDone = false;

String ssid, password, base, key, stt, chatModel, extraCA;
String phoneToken, apPassword, message, title = "READY";
uint16_t phonePort = 8765;
bool companionMode = true, answerAI = false, configuring = false;
bool bluetoothMode = false, bluetoothSetup = false, pendingWifiSetup = false;
helpermicbt::BluetoothLink bluetooth;
char bluetoothName[32]{}, bluetoothAddress[18]{};
String bluetoothError;
bool recording = false, busy = false, resultPage = false, uiReady = false;
bool aHeld = false, bHeld = false, pendingRecording = false, pendingSetup = false;
bool wasConnected = false, phoneOnline = false, phoneReady = false;
bool wifiMenu = false, wifiScanning = false, pairedWithPhone = false, pendingWifiMenu = false;
struct PhoneNote { String id, title; };
std::vector<PhoneNote> phoneNotes;
bool notesMenu = false, notesViewing = false, notesLoading = false, pendingNotesMenu = false;
size_t selectedNote = 0;
// Temporary display state only: the phone owns chat IDs, history and context.
static const char *const MENU_ITEMS[] = {"Continue chat", "New chat", "My chats", "Quick request", "Notes", "Settings", "Back"};
constexpr size_t MENU_COUNT = sizeof(MENU_ITEMS) / sizeof(MENU_ITEMS[0]);
struct ChatSummary { String id, title; unsigned count; };
std::vector<ChatSummary> phoneChats;
String activeChatTitle, menuError;
bool mainMenu = false, chatsMenu = false, chatsLoading = false;
size_t selectedMenu = 0, selectedChat = 0;
uint32_t lastShortM5 = 0;
constexpr uint32_t DOUBLE_CLICK_MS = 370;
struct NearbyWifi { String name; int16_t rssi; bool open; };
std::vector<NearbyWifi> nearby;
size_t selectedWifiRow = 0;
String pairPin;
uint32_t lastPairAttempt = 0;
uint32_t aStart = 0, bStart = 0, lastDraw = 0, lastHealth = 0, lastInbox = 0;
String lastInboxId, pendingInboxId, pendingInboxTitle, pendingInboxText, pendingAck;
uint8_t *storage = nullptr;
int16_t *audio = nullptr;
size_t used = 0;
float level = 0;
// Completed buffers (only) are valid for upload. The producer owns reserved
// offsets; its release callback runs on the M5Unified capture task.
std::atomic<size_t> captureCompleted{0}, captureReserved{0};
std::atomic<bool> captureEnabled{false}, captureFailed{false};

void onMicrophoneBlock(void *, void *data, size_t samples) {
  // Library invokes us after releasing the filled buffer. Maintain a second
  // queued request BEFORE the current one finishes, so audio is gapless.
  const size_t at = captureCompleted.fetch_add(samples, std::memory_order_release);
  if (at + samples > LIMIT) { captureFailed.store(true, std::memory_order_release); return; }
  if (!captureEnabled.load(std::memory_order_acquire)) return;
  const size_t next = captureReserved.load(std::memory_order_relaxed);
  if (next >= LIMIT) return;
  const size_t count = std::min(CHUNK, LIMIT - next);
  captureReserved.store(next + count, std::memory_order_relaxed);
  // record() from this callback at the same rate is explicitly supported by
  // M5Unified 0.2.29. Never call begin() or end() in this callback.
  if (!M5.Mic.record(audio + next, count, RATE)) captureFailed.store(true, std::memory_order_release);
}

std::vector<String> lines;
std::vector<uint8_t> lineStyles;
size_t topLine = 0, visibleResultEnd = 0;

enum class JobKind : uint8_t { Health, Inbox, Acknowledge, Recording, BluetoothHello, Pairing, NotesList, NoteDetail, ChatsList, ChatAction };
enum class JobStage : uint8_t { Connecting, Uploading, Queued, Transcribing, Thinking };
struct WorkerState {
  bool active = false, finished = false, success = false, ready = false;
  JobKind kind = JobKind::Health;
  JobStage stage = JobStage::Connecting;
  String result, heading, identifier;
  uint32_t generation = 0;
  bool saveBluetooth = false, saveComplete = false, saveSuccess = false;
} worker;
SemaphoreHandle_t workerMutex = nullptr;
std::atomic<bool> cancelWorker(false);

using WifiConnection = helpermic::WifiConnectionState;
portMUX_TYPE wifiStateMutex = portMUX_INITIALIZER_UNLOCKED;
WifiConnection wifiConnection;
bool coreFirstRetryUnused = true;

WifiConnection wifiSnapshot() {
  portENTER_CRITICAL(&wifiStateMutex);
  const WifiConnection snapshot = wifiConnection;
  portEXIT_CRITICAL(&wifiStateMutex);
  return snapshot;
}
bool wifiReady() { return wifiSnapshot().ready(); }
bool phoneLinkReady() { return bluetoothMode ? bluetooth.snapshot().authenticated : wifiReady(); }
void startBluetoothSetup();
void startBluetooth(bool pairing);

void wifiEvent(WiFiEvent_t event, WiFiEventInfo_t info) {
  const uint32_t now = millis();
  // Arduino dispatches these on its event task. Only plain state is touched
  // here; network commands, Strings and drawing stay outside this callback.
  portENTER_CRITICAL(&wifiStateMutex);
  switch (event) {
    case ARDUINO_EVENT_WIFI_STA_START: wifiConnection.driverStarted(now); break;
    case ARDUINO_EVENT_WIFI_STA_CONNECTED: wifiConnection.associated(now); break;
    case ARDUINO_EVENT_WIFI_STA_GOT_IP:
      if (info.got_ip.ip_info.ip.addr) wifiConnection.gotIp(now);
      break;
    case ARDUINO_EVENT_WIFI_STA_LOST_IP: wifiConnection.lostIp(now); break;
    case ARDUINO_EVENT_WIFI_STA_DISCONNECTED: {
      const uint8_t reason = info.wifi_sta_disconnected.reason ? info.wifi_sta_disconnected.reason : WIFI_REASON_UNSPECIFIED;
      const bool coreRetried = coreFirstRetryUnused && reason != WIFI_REASON_ASSOC_LEAVE;
      if (coreRetried) coreFirstRetryUnused = false;
      wifiConnection.disconnected(now, reason, coreRetried);
      break;
    }
    case ARDUINO_EVENT_WIFI_STA_STOP: wifiConnection.stopped(now); break;
    default: break;
  }
  portEXIT_CRITICAL(&wifiStateMutex);
}

const char *wifiReasonLabel(uint8_t reason) {
  switch (reason) {
    case WIFI_REASON_AUTH_EXPIRE: return "AUTH TIMEOUT/EXPIRED";
    case WIFI_REASON_AUTH_LEAVE: return "AP DEAUTHENTICATED";
    case WIFI_REASON_ASSOC_EXPIRE: return "ASSOCIATION EXPIRED";
    case WIFI_REASON_ASSOC_LEAVE: return "LINK LEFT";
    case WIFI_REASON_BEACON_TIMEOUT: return "BEACON TIMEOUT";
    case WIFI_REASON_NO_AP_FOUND: return "HOTSPOT NOT FOUND";
    case WIFI_REASON_AUTH_FAIL: return "AUTH REJECTED";
    case WIFI_REASON_ASSOC_FAIL: return "ASSOCIATION FAILED";
    case WIFI_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_REASON_HANDSHAKE_TIMEOUT: return "HANDSHAKE TIMEOUT";
    default: return "LINK DISCONNECTED";
  }
}

const char *wifiPhaseLabel(WifiConnection::Phase phase) {
  switch (phase) {
    case WifiConnection::Phase::Starting: return "STARTING WIFI";
    case WifiConnection::Phase::Connecting: return "CONNECTING TO HOTSPOT";
    case WifiConnection::Phase::WaitingForIp: return "WAITING FOR IP";
    default: return "WAITING FOR HOTSPOT";
  }
}

bool validToken(const String &token) {
  if (token.length() != 64) return false;
  for (size_t i = 0; i < token.length(); ++i)
    if (!((token[i] >= '0' && token[i] <= '9') || (token[i] >= 'a' && token[i] <= 'f'))) return false;
  return true;
}
bool validWifi(const String &name, const String &pass) {
  if (name.length() == 0 || name.length() > 32 || pass.length() > 63 || (pass.length() > 0 && pass.length() < 8)) return false;
  for (size_t i = 0; i < name.length(); ++i) if (name[i] == 0) return false;
  for (size_t i = 0; i < pass.length(); ++i) if (pass[i] == 0) return false;
  return true;
}
void header() {
  ui.fillSprite(BG);
  ui.setFont(&fonts::Font0); ui.setTextSize(1);
  ui.setTextWrap(false, false); ui.setTextColor(MUTED);
  ui.setCursor(10, 8); ui.print("HELPERMIC "); ui.print(VERSION);
  ui.setCursor(122, 8);
  const bool useBluetooth = bluetoothMode || bluetoothSetup;
  const bool connected = useBluetooth ? bluetooth.snapshot().authenticated : wifiReady();
  ui.setTextColor(connected ? UI_GREEN : MUTED);
  ui.print(useBluetooth ? (connected ? "BT OK" : "BT --") : (connected ? "WiFi OK" : "WiFi --"));
  ui.setTextColor(MUTED); ui.setCursor(202, 8);
  ui.printf("%d%%", int(M5.Power.getBatteryLevel()));
  ui.drawFastHLine(10, 22, 220, LINE);
}
void footer(const char *label) {
  ui.setFont(&fonts::Font0); ui.setTextSize(1); ui.setTextColor(MUTED);
  ui.setCursor(10, 119); ui.print(label);
}
// Match the 12 px body text for math scripts and use native 16 px for main symbols.
void selectMathFont(int size) {
  if(size>=16) ui.setFont(&fonts::efontCN_16_b);
  else ui.setFont(&fonts::efontCN_12);
  ui.setTextSize(1);
}
void selectBodyFont() {
  ui.setFont(&fonts::efontCN_12);
  ui.setTextSize(1);
}
int measureMath(const std::string& text,int size) {
  selectMathFont(size);
  return ui.textWidth(text.c_str());
}
void paintMath(const stickmath::Box& box,int x,int baseline,uint16_t color) {
  ui.setTextColor(color);
  for(const auto& op:box.ops) {
    if(op.line) {
      ui.drawLine(x+op.x,baseline+op.y,x+op.x2,baseline+op.y2,color);
      // Keep long horizontal rules prominent without bloating small arrow heads.
      if(op.y==op.y2&&std::abs(op.x2-op.x)>=8)
        ui.drawLine(x+op.x,baseline+op.y+1,x+op.x2,baseline+op.y2+1,color);
    } else {
      selectMathFont(op.size);
      ui.setCursor(x+op.x,baseline+op.y);
      ui.print(op.text.c_str());
    }
  }
  selectBodyFont();
}
String fitLabel(String label, int width) {
  while (label.length() && ui.textWidth(label.c_str()) > width) {
    size_t end = label.length() - 1;
    while (end && (uint8_t(label[end]) & 0xC0) == 0x80) --end;
    label.remove(end);
  }
  return label;
}
void draw() {
  if (!uiReady) return;
  header();
  const auto bt = bluetooth.snapshot();
  if (bt.confirmation) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 31); ui.print("COMPARE WITH PHONE");
    ui.setTextSize(3); ui.setTextColor(TFT_WHITE); ui.setCursor(57, 55); ui.printf("%06u", unsigned(bt.number));
    ui.setTextSize(1); ui.setTextColor(MUTED); ui.setCursor(10, 91); ui.print("Accept only matching numbers");
    footer("M5: yes   B: no");
  } else if (wifiMenu) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 31);
    ui.print(wifiScanning ? "SCANNING 2.4 GHz..." : "SELECT PHONE HOTSPOT");
    if (wifiScanning) {
      ui.setTextColor(MUTED); ui.setCursor(10, 59); ui.print("Looking for nearby networks...");
    } else {
      const size_t total = nearby.size() + 5;
      const size_t first = (selectedWifiRow / 4) * 4;
      for (size_t j = 0; j < 4 && first + j < total; ++j) {
        const size_t i = first + j; const int y = 44 + int(j) * 18;
        if (i == selectedWifiRow) ui.fillRoundRect(7, y - 2, 226, 18, 5, 0x214C);
        ui.setFont(&fonts::efontCN_12); ui.setTextSize(1);
        ui.setTextColor(i == selectedWifiRow ? TFT_WHITE : MUTED);
        ui.setCursor(12, y);
        if (i < nearby.size()) {
          String label = nearby[i].name;
          while (label.length() && ui.textWidth(label.c_str()) > 158) {
            size_t end = label.length() - 1;
            while (end && (uint8_t(label[end]) & 0xC0) == 0x80) --end;
            label.remove(end);
          }
          ui.print(label);
          ui.setFont(&fonts::Font0); ui.setCursor(178, y + 1);
          ui.printf("%ddB%s", int(nearby[i].rssi), nearby[i].open ? " OPEN" : "");
        } else {
          static const char *actions[] = {"SCAN AGAIN", "PAIR PHONE AGAIN", "BLUETOOTH SETUP", "LEGACY APP SETUP", "BACK"};
          ui.print(actions[i - nearby.size()]);
        }
      }
      if (nearby.empty()) {
        ui.setTextColor(UI_RED); ui.setCursor(10, 30); ui.print("NO 2.4 GHz NETWORKS");
      }
    }
    footer("M5 select   B next   Hold B back");
  } else if (mainMenu || chatsMenu) {
    selectBodyFont();
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 29);
    ui.print(mainMenu ? "MAIN MENU" : "PHONE CHATS");
    ui.setTextColor(MUTED); ui.setCursor(160, 29);
    ui.printf("%u/%u", unsigned(mainMenu ? selectedMenu + 1 : (phoneChats.empty() ? 0 : selectedChat + 1)),
        unsigned(mainMenu ? MENU_COUNT : phoneChats.size()));
    const size_t count = mainMenu ? MENU_COUNT : phoneChats.size();
    const size_t selected = mainMenu ? selectedMenu : selectedChat;
    if (chatsMenu && chatsLoading) {
      ui.setCursor(10, 59); ui.print("Loading from phone...");
    } else if (chatsMenu && phoneChats.empty()) {
      ui.setCursor(10, 59); ui.print("No chats. Create a new one.");
    } else {
      const size_t first = (selected / 4) * 4;
      for (size_t j = 0; j < 4 && first + j < count; ++j) {
        size_t i = first + j; int y = 44 + int(j) * 17;
        if (i == selected) ui.fillRoundRect(7, y - 2, 226, 17, 4, 0x214C);
        ui.setTextColor(i == selected ? TFT_WHITE : MUTED);
        ui.setCursor(12, y);
        String label = mainMenu ? String(MENU_ITEMS[i]) : phoneChats[i].title;
        ui.print(fitLabel(label, mainMenu ? 212 : 177));
        if (!mainMenu) { ui.setCursor(194, y); ui.printf("%u", phoneChats[i].count); }
      }
    }
    footer(menuError.isEmpty() ? "M5 select  B next  Hold B back" : menuError.c_str());
  } else if (notesMenu) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 31); ui.print("PHONE NOTES");
    ui.setTextColor(MUTED); ui.setCursor(165, 31);
    ui.printf("%u items", unsigned(phoneNotes.size()));
    ui.setFont(&fonts::efontCN_12); ui.setTextSize(1);
    if (notesLoading) {
      ui.setTextColor(MUTED); ui.setCursor(10, 57); ui.print("Loading from phone...");
    } else if (phoneNotes.empty()) {
      ui.setTextColor(MUTED); ui.setCursor(10, 57); ui.print("No notes on phone.");
      ui.setCursor(10, 74); ui.print("Create one in HelperMic.");
    } else {
      const size_t first = (selectedNote / 4) * 4;
      for (size_t j = 0; j < 4 && first + j < phoneNotes.size(); ++j) {
        const size_t index = first + j;
        const int y = 44 + int(j) * 17;
        if (index == selectedNote) ui.fillRoundRect(7, y - 2, 226, 17, 4, 0x214C);
        ui.setTextColor(index == selectedNote ? TFT_WHITE : MUTED);
        ui.setCursor(12, y);
        String label = phoneNotes[index].title;
        while (label.length() && ui.textWidth(label.c_str()) > 205) {
          size_t end = label.length() - 1;
          while (end && (uint8_t(label[end]) & 0xC0) == 0x80) --end;
          label.remove(end);
        }
        ui.print(label);
      }
    }
    footer("M5 open   B next   Hold B back");
  } else if (configuring && bluetoothSetup) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 31); ui.print("BLUETOOTH SETUP");
    ui.setTextColor(TFT_WHITE); ui.setCursor(10, 49); ui.print(bluetoothName);
    ui.setTextColor(MUTED); ui.setCursor(10, 65); ui.print("Pair in phone Bluetooth settings");
    ui.setCursor(10, 83);
    ui.print(bluetoothError.isEmpty() ? (bt.serverReady ? (bt.discoverableReady ? "VISIBLE / PAIR FROM PHONE" : "Starting discovery...") : "Starting SPP service...") : bluetoothError.substring(0, 35));
    if (bt.error) {
      ui.setCursor(10, 101);
      ui.printf("BT 0x%04X %s", unsigned(bt.error), bt.errorStep);
    }
    footer("Short B: WiFi setup");
  } else if (configuring) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 31); ui.print("CONNECT IN HELPERMIC APP");
    ui.setTextColor(TFT_WHITE); ui.setCursor(10, 49); ui.print("WiFi: HelperMic-Setup");
    ui.setCursor(10, 65); ui.print("Password: "); ui.print(apPassword);
    ui.setTextColor(MUTED); ui.setCursor(10, 86); ui.print("Setup IP: 192.168.4.1");
    footer(leaveSetupAt ? "Saved. Enable phone hotspot" : "Short B: Bluetooth setup");
  } else if (resultPage) {
    ui.setTextColor(UI_BLUE); ui.setCursor(10, 29); ui.print(title);
    ui.setTextColor(MUTED); ui.setCursor(184, 29);
    ui.printf("%u/%u", unsigned(topLine + 1), unsigned(lines.size()));
    ui.setFont(&fonts::efontCN_12); ui.setTextSize(1); ui.setTextColor(TFT_WHITE);
    int y = 42;
    visibleResultEnd = topLine;
    for (size_t i = topLine; i < lines.size(); ++i) {
      const uint8_t style = i < lineStyles.size() ? lineStyles[i] : 0;
      stickmath::Box math;
      const bool formula = style == 4;
      if (formula) math = stickmath::fit(lines[i].c_str(),measureMath,218,72);
      const int h = formula && math.ok ? std::max(14,math.above+math.below+4) : 14;
      if (y+h>116) break;
      if (formula) ui.fillRoundRect(7,y-1,226,h,3,TFT_BLACK);
      else if (style==2) ui.fillRoundRect(7,y-1,226,h,3,0x2104);
      const uint16_t color=formula?TFT_WHITE:style==1?UI_BLUE:style==2?UI_GREEN:style==3?MUTED:TFT_WHITE;
      if (formula && math.ok) paintMath(math,(240-math.w)/2,y+2+math.above,color);
      else {
        selectBodyFont(); ui.setTextColor(color);
        ui.setCursor(style==2||formula?12:10,y);ui.print(lines[i]);
      }
      y+=h;visibleResultEnd=i+1;
    }
    footer(notesViewing ? "M5 up B down Hold B: notes" : "2x M5 menu  M5 up  B down");
  } else {
    const WifiConnection connection = wifiSnapshot();
    const uint16_t accent = recording ? UI_RED : UI_BLUE;
    ui.fillCircle(15, 35, 4, accent); ui.setTextColor(TFT_WHITE);
    ui.setCursor(25, 31);
    if (busy || recording) ui.print(title);
    else if (bluetoothMode && !bt.authenticated) ui.print(bt.connected ? "CONNECTING PHONE" : "WAITING FOR BLUETOOTH");
    else if (!bluetoothMode && !connection.ready()) ui.print(wifiPhaseLabel(connection.phase()));
    else if (!companionMode) ui.print("READY / DIRECT API");
    else ui.print(phoneOnline && phoneReady ? "PHONE READY" : phoneOnline ? "CHECK MODEL IN APP" : "OPEN HELPERMIC APP");
    if (busy) {
      ui.setCursor(10, 49); ui.print(message);
      for (int i = 0; i < 5; ++i) {
        const int h = 6 + int(20 * (0.5f + 0.5f * sinf(i * 0.9f + millis() * 0.008f)));
        ui.fillRoundRect(87 + i * 14, 81 - h / 2, 7, h, 3, UI_BLUE);
      }
      footer("Hold B: cancel + setup");
    } else if (recording) {
      ui.setTextSize(2); ui.setCursor(10, 47); ui.printf("%04.1f / 30s", double(used) / RATE);
      for (int i = 0; i < 36; ++i) {
        const int h = 2 + int(level * (0.25f + 0.75f * fabsf(sinf(i * 0.7f + millis() * 0.008f))));
        ui.fillRoundRect(12 + i * 6, 84 - h / 2, 3, h, 1, accent);
      }
      ui.fillRoundRect(10, 103, 220, 5, 2, LINE);
      const int w = int(220.0 * used / LIMIT);
      if (w > 0) ui.fillRoundRect(10, 103, w, 5, 2, accent);
      footer("Release M5 to send");
    } else if (!bluetoothMode && connection.ready() && companionMode && !pairedWithPhone) {
      ui.setTextColor(UI_BLUE); ui.setCursor(10, 50); ui.print("PAIR IN HELPERMIC APP");
      ui.setTextColor(TFT_WHITE); ui.setTextSize(2); ui.setCursor(14, 68); ui.print(pairPin);
      ui.setTextSize(1); ui.setTextColor(MUTED); ui.setCursor(10, 102); ui.print("Enter this code in the app");
      footer("Hold B: WiFi networks");
    } else if (bluetoothMode) {
      ui.setTextSize(1); ui.setTextColor(MUTED);
      ui.setCursor(10, 50); ui.print(bluetoothName);
      selectBodyFont(); ui.setCursor(10, 68);
      ui.print(fitLabel(activeChatTitle.isEmpty() ? String("Quick request / no context") : String("Chat: ") + activeChatTitle, 218));
      ui.setFont(&fonts::Font0);
      ui.setCursor(10, 86); ui.print(bt.authenticated ? "Local Bluetooth link connected" : "Enable link in HelperMic app");
      ui.setCursor(10, 101);
      if (bt.error) ui.printf("BT 0x%04X %s", unsigned(bt.error), bt.errorStep);
      else if (!bluetoothError.isEmpty()) ui.print(bluetoothError.substring(0, 35));
      footer("Hold M5: REC   Hold B: WiFi");
    } else {
      ui.setTextSize(1); ui.setTextColor(MUTED);
      ui.setCursor(10, 50); ui.print("SSID "); ui.print(ssid.substring(0, 30));
      ui.setCursor(10, 68);
      if (connection.ready()) ui.print("PHONE " + WiFi.gatewayIP().toString());
      else if (connection.phase() == WifiConnection::Phase::Waiting)
        ui.printf("Retry in %us (every 10s)", unsigned((connection.retryInMs(millis()) + 999) / 1000));
      else ui.print("Allowing up to 30s to connect");
      ui.setCursor(10, 86);
      if (connection.lastReason()) ui.printf("Last %u: %s", unsigned(connection.lastReason()), wifiReasonLabel(connection.lastReason()));
      else ui.print("2.4 GHz phone hotspot");
      ui.setCursor(10, 101);
      if (connection.lastError() == WifiConnection::WatchdogError) ui.print("Connection timeout: restarting");
      else if (connection.lastError()) ui.printf("WiFi command: 0x%04X", unsigned(connection.lastError()));
      else if (connection.ready() && companionMode && !phoneOnline) ui.print("WiFi up; check app connection");
      footer("Hold M5: REC   Hold B: WiFi");
    }
  }
  ui.pushSprite(0, 0); lastDraw = millis();
}
String compactMarkdownLine(String text, uint8_t &kind, bool &fenced) {
  text.trim();
  if ((text.length() >= 3 && text[0] == char(96) && text[1] == char(96) && text[2] == char(96))
     || text.startsWith("~~~")) {
    fenced = !fenced; kind = 2; return fenced ? "CODE:" : "";
  }
  if (fenced) { kind = 2; return text; }
  if (text.startsWith("#")) {
    while (text.startsWith("#")) text.remove(0, 1);
    text.trim(); kind = 1;
  } else if (text.startsWith(">")) {
    text.remove(0, 1); text.trim(); text = "│ " + text; kind = 3;
  } else if (text.startsWith("- [ ] ") || text.startsWith("- [x] ") || text.startsWith("- [X] ")) {
    text = (text[3] == ' ' ? "☐ " : "☑ ") + text.substring(6);
  } else if (text.startsWith("- ") || text.startsWith("* ") || text.startsWith("+ ")) {
    text = "• " + text.substring(2);
  }
  text.replace("**", ""); text.replace("__", ""); text.replace("~~", "");
  if (text.length() >= 2 && text[0] == char(96) && text[text.length()-1] == char(96)) {
    text.remove(0, 1); text.remove(text.length()-1); kind = 2;
  } else text.replace(String(char(96)), "");
  for (int pass = 0; pass < 12; ++pass) {
    int l = text.indexOf('['), m = l < 0 ? -1 : text.indexOf("](", l);
    int end = m < 0 ? -1 : text.indexOf(')', m + 2);
    if (end < 0) break;
    text = text.substring(0, l) + text.substring(l + 1, m) + text.substring(end + 1);
  }
  return text;
}
void showResult(const String &name, const String &text) {
  recording = false; busy = false; resultPage = true; title = name;
  lines.clear(); lineStyles.clear(); topLine = 0; visibleResultEnd = 0;
  ui.setFont(&fonts::efontCN_12); ui.setTextSize(1);
  bool codeFence = false;
  auto addWrapped = [&](String content, uint8_t style) {
    if (lines.size() >= 500) return;
    if (content.isEmpty()) { lines.push_back(""); lineStyles.push_back(style); return; }
    String line, word;
    const int width = style == 2 || style == 4 ? 208 : 218;
    auto commit = [&]() {
      if (lines.size() >= 500) return;
      lines.push_back(line); lineStyles.push_back(style); line = "";
    };
    auto flushWord = [&]() {
      if (word.isEmpty()) return;
      const String candidate = line.isEmpty() ? word : line + " " + word;
      if (ui.textWidth(candidate.c_str()) <= width) { line = candidate; word = ""; return; }
      if (!line.isEmpty()) commit();
      for (size_t j = 0; j < word.length();) {
        const uint8_t c = uint8_t(word[j]);
        size_t n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
        if (j + n > word.length()) n = word.length() - j;
        const String letter = word.substring(j, j + n);
        if (!line.isEmpty() && ui.textWidth((line + letter).c_str()) > width) commit();
        line += letter; j += n;
      }
      word = "";
    };
    for (size_t i = 0; i < content.length();) {
      const uint8_t c = uint8_t(content[i]);
      const size_t n = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
      if (c == ' ' || c == '\t') flushWord();
      else if (i + n <= content.length()) word += content.substring(i, i + n);
      i += n;
    }
    flushWord();
    if (!line.isEmpty()) commit();
  };
  String raw = text.substring(0, std::min(size_t(text.length()), size_t(notesViewing ? 9000 : 6000)));
  raw.replace("\r\n", "\n");
  stickmath::Splitter splitter;
  auto addPlain = [&](String segment) {
    selectBodyFont();
    uint8_t style = 0;
    segment = compactMarkdownLine(segment,style,codeFence);
    addWrapped(segment,style);
  };
  auto addMath = [&](const std::string& source) {
    for(const auto& row:stickmath::wrap(source,measureMath,218,72)) {
      if(lines.size()>=500)break;
      if(row.math) {lines.push_back(String(row.source.c_str()));lineStyles.push_back(4);}
      else {selectBodyFont();addWrapped(String(row.source.c_str()),2);}
    }
    selectBodyFont();
  };
  for (size_t from = 0; from < raw.length() && lines.size() < 500;) {
    int end = raw.indexOf('\n', from);
    if (end < 0) end = raw.length();
    String segment = raw.substring(from, size_t(end));
    String trimmed=segment;trimmed.trim();
    if(codeFence || (!splitter.pending()&&(trimmed.startsWith("~~~") || (trimmed.length()>=3 && trimmed[0]==char(96)&&trimmed[1]==char(96)&&trimmed[2]==char(96)))))
      addPlain(segment);
    else {
      for(const auto& span:splitter.line(segment.c_str())) {
        if(lines.size()>=500)break;
        if(span.math) addMath(span.text);
        else addPlain(String(span.text.c_str()));
      }
    }
    from = size_t(end) + 1;
  }
  if(splitter.pending())addPlain(String(splitter.finish().c_str()));
  if (lines.empty()) { lines.push_back("(empty)"); lineStyles.push_back(0); }
  draw();
}

void error(const String &text) { showResult("ERROR", text); }
void working(const char *name, const char *detail) {
  busy = true; resultPage = false; title = name; message = detail; draw();
}

String newPairingToken();
void openWifiMenu();
void loadConfig() {
  // Older firmwares' direct HTTP/HTTPS API credentials remain usable after upgrade.
  ssid = prefs.getString("ssid", ""); password = prefs.getString("pass", "");
  base = prefs.getString("base", "https://api.openai.com/v1");
  key = prefs.getString("key", ""); stt = prefs.getString("stt", "gpt-4o-mini-transcribe");
  chatModel = prefs.getString("chat", "gpt-4o-mini"); answerAI = prefs.getBool("ai", false);
  extraCA = prefs.getString("ca", "");
  companionMode = !prefs.isKey("base");
  const String config = prefs.getString("phone_cfg", "");
  if (config.length() > 0 && config.length() <= MAX_SETUP_BODY) {
    JsonDocument doc;
    if (!deserializeJson(doc, config)) {
      const String s = doc["ssid"] | "", p = doc["password"] | "", token = doc["token"] | "";
      const int port = doc["phone_port"] | 8765;
      const String transport = doc["transport"] | "wifi";
      const bool bt = transport == "bluetooth";
      if ((transport == "wifi" || bt) && ((bt && s.isEmpty()) || validWifi(s, p)) && validToken(token) && port >= 1024 && port <= 65535) {
        ssid = s; password = p; phoneToken = token; phonePort = uint16_t(port); companionMode = true; bluetoothMode = bt;
      }
    }
  }
  // Prefer the SSID selected on the stick over legacy app-provisioned Wi-Fi.
  const String selected = prefs.getString("wifi_selected", "");
  if (!selected.isEmpty() && selected.length() < 256) {
    JsonDocument choice;
    if (!deserializeJson(choice, selected) && choice["ssid"].is<const char *>() &&
        choice["password"].is<const char *>()) {
      const String name = choice["ssid"].as<String>(), pass = choice["password"].as<String>();
      if (validWifi(name, pass)) {
        ssid = name; password = pass; bluetoothMode = false; companionMode = true;
      }
    }
  }
  const String localToken = prefs.getString("local_token", "");
  if (validToken(localToken)) {
    phoneToken = localToken; companionMode = true;
    pairedWithPhone = prefs.getBool("paired_phone", false);
  } else pairedWithPhone = validToken(phoneToken);
  if (!pairedWithPhone && companionMode) {
    if (!validToken(phoneToken)) {
      phoneToken = newPairingToken();
      prefs.putString("local_token", phoneToken);
      prefs.putBool("paired_phone", false);
    }
    pairPin = String(10000000UL + (esp_random() % 90000000UL));
    lastPairAttempt = millis() - 7000;
  }
}
String newPairingToken() {
  char result[65]; static const char hex[] = "0123456789abcdef";
  for (int i = 0; i < 32; ++i) {
    const uint8_t b = uint8_t(esp_random());
    result[i * 2] = hex[b >> 4]; result[i * 2 + 1] = hex[b & 15];
  }
  result[64] = 0; return String(result);
}
void renewPairing() {
  const String token = newPairingToken();
  if (prefs.putString("local_token", token) != token.length()) { error("Could not save pairing token"); return; }
  prefs.putBool("paired_phone", false);
  phoneToken = token; pairedWithPhone = false;
  pairPin = String(10000000UL + (esp_random() % 90000000UL));
  lastPairAttempt = millis() - 7000;
}

void resetSetupClient() {
  setupClient.stop(); setupHeaders = ""; setupBody = "";
  setupMethod = ""; setupPath = ""; setupContentLength = -1; setupHeadersDone = false;
}
void setupReply(int code, const String &body) {
  const char *reason = code == 200 ? "OK" : code == 400 ? "Bad Request" : code == 404 ? "Not Found" : code == 413 ? "Payload Too Large" : "Error";
  setupClient.printf("HTTP/1.1 %d %s\r\nContent-Type: application/json; charset=utf-8\r\nContent-Length: %u\r\nConnection: close\r\nCache-Control: no-store\r\n\r\n", code, reason, unsigned(body.length()));
  setupClient.print(body);
  // TCP's queued bytes are sent before closing; the delayed AP shutdown below
  // gives the Android client time to consume the response and release Wi-Fi.
  resetSetupClient();
}
void setupError(int code, const char *messageText) {
  JsonDocument doc; doc["error"] = messageText;
  String out; serializeJson(doc, out); setupReply(code, out);
}
void processSetupRequest() {
  if (setupMethod == "GET" && setupPath == "/api/info") {
    JsonDocument doc;
    doc["protocol"] = 1; doc["device"] = "HelperMic"; doc["version"] = VERSION;
    doc["device_id"] = WiFi.macAddress(); doc["mode"] = "setup";
    doc["configured"] = ssid.length() > 0;
    String out; serializeJson(doc, out); setupReply(200, out); return;
  }
  if (setupMethod != "POST" || setupPath != "/api/provision") { setupError(404, "Use the HelperMic Android app"); return; }
  if (leaveSetupAt) { setupError(409, "Configuration already saved"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, setupBody) || !doc.is<JsonObject>() || !doc["protocol"].is<int>() || doc["protocol"].as<int>() != 1 ||
      !doc["ssid"].is<const char *>() || !doc["password"].is<const char *>() || !doc["token"].is<const char *>() || !doc["phone_port"].is<int>()) {
    setupError(400, "Invalid protocol or configuration JSON"); return;
  }
  const String s = doc["ssid"].as<String>(), p = doc["password"].as<String>(), token = doc["token"].as<String>();
  const int port = doc["phone_port"].as<int>();
  // Reject embedded JSON NULs: Arduino String APIs and Wi-Fi drivers use C strings.
  if (doc["ssid"].as<JsonString>().size() != s.length() || doc["password"].as<JsonString>().size() != p.length() ||
      !validWifi(s, p) || !validToken(token) || port < 1024 || port > 65535) {
    setupError(400, "SSID must be 1-32 bytes, password empty or 8-63 bytes, token 64 lowercase hex characters, port 1024-65535"); return;
  }
  JsonDocument clean;
  clean["ssid"] = s; clean["password"] = p; clean["token"] = token; clean["phone_port"] = port; clean["transport"] = "wifi";
  String stored; serializeJson(clean, stored);
  // One NVS value makes the settings update atomic if power is interrupted.
  if (prefs.putString("phone_cfg", stored) != stored.length()) { setupError(500, "Could not save settings"); return; }
  prefs.remove("wifi_selected"); prefs.remove("local_token"); prefs.remove("paired_phone");
  ssid = s; password = p; phoneToken = token; phonePort = uint16_t(port);
  companionMode = true; bluetoothMode = false; pairedWithPhone = true; pairPin = "";
  setupReply(200, "{\"ok\":true,\"protocol\":1,\"retry_seconds\":10}");
  leaveSetupAt = millis() + 1800; draw();
}
bool parseSetupHeaders() {
  const int firstEnd = setupHeaders.indexOf("\r\n"), firstSpace = setupHeaders.indexOf(' ');
  const int secondSpace = firstSpace < 0 ? -1 : setupHeaders.indexOf(' ', firstSpace + 1);
  if (firstEnd < 0 || firstSpace < 1 || secondSpace <= firstSpace || secondSpace >= firstEnd) return false;
  setupMethod = setupHeaders.substring(0, firstSpace);
  setupPath = setupHeaders.substring(firstSpace + 1, secondSpace);
  const String version = setupHeaders.substring(secondSpace + 1, firstEnd);
  if (version != "HTTP/1.1" && version != "HTTP/1.0") return false;
  String contentType;
  for (int pos = firstEnd + 2; pos < int(setupHeaders.length()) - 2;) {
    const int end = setupHeaders.indexOf("\r\n", pos);
    if (end < 0 || end == pos) break;
    const int colon = setupHeaders.indexOf(':', pos);
    if (colon < pos || colon >= end) return false;
    String name = setupHeaders.substring(pos, colon), value = setupHeaders.substring(colon + 1, end);
    name.toLowerCase(); value.trim();
    if (name == "content-length") {
      if (setupContentLength >= 0 || value.isEmpty() || value.length() > 7) return false;
      for (size_t i = 0; i < value.length(); ++i) if (value[i] < '0' || value[i] > '9') return false;
      setupContentLength = value.toInt();
    } else if (name == "transfer-encoding") return false;
    else if (name == "content-type") { contentType = value; contentType.toLowerCase(); }
    pos = end + 2;
  }
  if (setupMethod == "POST") {
    if (setupContentLength <= 0 || !contentType.startsWith("application/json")) return false;
  } else if (setupMethod == "GET") {
    if (setupContentLength > 0) return false;
    setupContentLength = 0;
  } else return false;
  return true;
}
void handleSetupClient() {
  if (!setupClient) {
    resetSetupClient();
    setupClient = setupServer.available();
    if (!setupClient) return;
    setupClient.setNoDelay(true); setupClient.setTimeout(500);
    setupClientStarted = millis(); setupHeaders.reserve(MAX_SETUP_HEADERS); setupBody.reserve(MAX_SETUP_BODY);
  }
  if (millis() - setupClientStarted > 4000) { setupError(408, "Request timed out"); return; }
  for (int budget = 0; budget < 512 && setupClient.available(); ++budget) {
    const char c = char(setupClient.read());
    if (!setupHeadersDone) {
      if (setupHeaders.length() >= MAX_SETUP_HEADERS) { setupError(413, "Headers too large"); return; }
      setupHeaders += c;
      if (setupHeaders.endsWith("\r\n\r\n")) {
        if (!parseSetupHeaders()) { setupError(400, "Malformed request headers"); return; }
        if (setupContentLength > int(MAX_SETUP_BODY)) { setupError(413, "Configuration too large"); return; }
        setupHeadersDone = true;
        if (setupContentLength == 0) { processSetupRequest(); return; }
      }
    } else {
      setupBody += c;
      if (int(setupBody.length()) == setupContentLength) { processSetupRequest(); return; }
    }
  }
  if (!setupClient.connected() && !setupClient.available()) resetSetupClient();
}
void restartWifiDriver() {
  portENTER_CRITICAL(&wifiStateMutex);
  wifiConnection.start(millis());
  portEXIT_CRITICAL(&wifiStateMutex);
  // STA_START is the barrier separating old disconnect/stop events from this
  // generation. No connect is issued until both start and configuration finish.
  WiFi.setAutoReconnect(false);
  esp_err_t result = ESP_OK;
  if (!WiFi.mode(WIFI_OFF) || !WiFi.mode(WIFI_STA)) result = ESP_FAIL;
  if (result == ESP_OK) WiFi.setSleep(false); // Avoid modem-sleep delays on phone hotspots.
  if (result == ESP_OK && !WiFi.config(IPAddress(), IPAddress(), IPAddress())) result = ESP_FAIL;
  if (result == ESP_OK) {
    wifi_config_t config{};
    memcpy(config.sta.ssid, ssid.c_str(), min(ssid.length(), sizeof(config.sta.ssid)));
    memcpy(config.sta.password, password.c_str(), min(password.length(), sizeof(config.sta.password)));
    config.sta.scan_method = WIFI_ALL_CHANNEL_SCAN;
    config.sta.sort_method = WIFI_CONNECT_AP_BY_SIGNAL;
    config.sta.threshold.rssi = -127;
    config.sta.threshold.authmode = password.isEmpty() ? WIFI_AUTH_OPEN : WIFI_AUTH_WPA2_PSK;
    config.sta.pmf_cfg.capable = true;
    result = esp_wifi_set_config(WIFI_IF_STA, &config);
  }
  const uint32_t now = millis();
  portENTER_CRITICAL(&wifiStateMutex);
  wifiConnection.configured(now, result);
  portEXIT_CRITICAL(&wifiStateMutex);
}
void startStation() {
  wifiMenu = false; wifiScanning = false; nearby.clear(); WiFi.scanDelete();
  bluetooth.end(); bluetoothMode = false; bluetoothSetup = false;
  configuring = false; leaveSetupAt = 0; phoneOnline = false; phoneReady = false; wasConnected = false;
  resetSetupClient(); setupServer.end();
  lastHealth = millis() - HEALTH_INTERVAL_MS; lastInbox = millis() - INBOX_INTERVAL_MS;
  restartWifiDriver();
  resultPage = false; busy = false; title = "WAITING FOR HOTSPOT"; draw();
}
void startPortal() {
  wifiMenu = false; wifiScanning = false; nearby.clear(); WiFi.scanDelete();
  bluetooth.end(); bluetoothMode = false; bluetoothSetup = false;
  configuring = true; busy = false; recording = false; resultPage = false;
  pendingRecording = false; pendingSetup = false; leaveSetupAt = 0; aHeld = false; bHeld = false;
  pendingInboxId = ""; pendingInboxTitle = ""; pendingInboxText = ""; pendingAck = ""; lastInboxId = "";
  portENTER_CRITICAL(&wifiStateMutex);
  wifiConnection.disable();
  portEXIT_CRITICAL(&wifiStateMutex);
  phoneOnline = false; phoneReady = false; wasConnected = false;
  M5.Mic.end(); resetSetupClient(); setupServer.end();
  apPassword = String(10000000UL + (esp_random() % 90000000UL));
  if (!WiFi.mode(WIFI_OFF) || !WiFi.mode(WIFI_AP) || !WiFi.softAP("HelperMic-Setup", apPassword.c_str())) {
    configuring = false; error("Could not start setup WiFi. Restart the stick."); return;
  }
  setupServer.begin(); setupServer.setNoDelay(true); draw();
}
void startBluetooth(bool pairing) {
  wifiMenu = false; wifiScanning = false; nearby.clear(); WiFi.scanDelete();
  configuring = pairing; bluetoothSetup = pairing; bluetoothMode = true;
  busy = recording = resultPage = pendingRecording = pendingSetup = false;
  pendingWifiSetup = false; leaveSetupAt = 0; aHeld = bHeld = false;
  phoneOnline = phoneReady = wasConnected = false; bluetoothError = "";
  pendingInboxId = ""; pendingInboxTitle = ""; pendingInboxText = ""; pendingAck = ""; lastInboxId = "";
  M5.Mic.end(); resetSetupClient(); setupServer.end();
  portENTER_CRITICAL(&wifiStateMutex);
  wifiConnection.disable();
  portEXIT_CRITICAL(&wifiStateMutex);
  if (!WiFi.mode(WIFI_OFF)) {
    bluetoothError = "WiFi stop failed. Restart stick."; draw(); return;
  }
  if (pairing) bluetooth.disconnect(bluetooth.snapshot().generation);
  if (!bluetooth.begin(bluetoothName)) {
    bluetoothError = "Bluetooth init failed. Try restart."; draw(); return;
  }
  bluetooth.setPairing(pairing);
  lastHealth = millis() - HEALTH_INTERVAL_MS; lastInbox = millis() - INBOX_INTERVAL_MS;
  draw();
}
void startBluetoothSetup() { startBluetooth(true); }
void scanWifiMenu() {
  wifiScanning = true; selectedWifiRow = 0; nearby.clear(); draw();
  if (!WiFi.mode(WIFI_STA)) { wifiScanning = false; draw(); return; }
  const int count = WiFi.scanNetworks(false, false);
  if (count > 0) {
    for (int i = 0; i < count && nearby.size() < 16; ++i) {
      const String name = WiFi.SSID(i);
      if (name.isEmpty() || name.length() > 32) continue;
      const int32_t rssi = WiFi.RSSI(i);
      const bool open = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
      bool duplicate = false;
      for (auto &entry : nearby) {
        if (entry.name == name) {
          duplicate = true;
          if (rssi > entry.rssi) { entry.rssi = int16_t(rssi); entry.open = open; }
          break;
        }
      }
      if (!duplicate) nearby.push_back({name, int16_t(rssi), open});
    }
  }
  WiFi.scanDelete();
  for (size_t i = 0; i < nearby.size(); ++i)
    for (size_t j = i + 1; j < nearby.size(); ++j)
      if (nearby[j].rssi > nearby[i].rssi) std::swap(nearby[i], nearby[j]);
  wifiScanning = false; draw();
}
void openWifiMenu() {
  if (recording) return;
  mainMenu = chatsMenu = chatsLoading = false; menuError = ""; phoneChats.clear();
  notesMenu = notesViewing = notesLoading = pendingNotesMenu = false; lastShortM5 = 0;
  wifiMenu = true; busy = false; resultPage = false; pendingWifiMenu = false;
  aHeld = bHeld = false; pendingRecording = false; phoneOnline = phoneReady = false;
  bluetooth.end(); bluetoothMode = false; bluetoothSetup = false; configuring = false;
  portENTER_CRITICAL(&wifiStateMutex); wifiConnection.disable(); portEXIT_CRITICAL(&wifiStateMutex);
  M5.Mic.end(); resetSetupClient(); setupServer.end();
  WiFi.setAutoReconnect(false); WiFi.mode(WIFI_OFF);
  scanWifiMenu();
}
void selectWifiMenu() {
  if (selectedWifiRow < nearby.size()) {
    const NearbyWifi choice = nearby[selectedWifiRow];
    const String pass = choice.open ? "" : HOTSPOT_PASSWORD;
    JsonDocument doc; doc["ssid"] = choice.name; doc["password"] = pass;
    String saved; serializeJson(doc, saved);
    if (!validWifi(choice.name, pass) || prefs.putString("wifi_selected", saved) != saved.length()) {
      error("Unable to save selected WiFi. Retry."); return;
    }
    ssid = choice.name; password = pass; bluetoothMode = false; companionMode = true;
    startStation(); return;
  }
  const size_t index = selectedWifiRow - nearby.size();
  if (index == 0) scanWifiMenu();
  else if (index == 1) {
    renewPairing();
    if (!ssid.isEmpty()) startStation(); else draw();
  } else if (index == 2) {
    prefs.remove("wifi_selected"); startBluetoothSetup();
  } else if (index == 3) startPortal();
  else if (!ssid.isEmpty()) startStation();
  else scanWifiMenu();
}

void serviceWifi() {
  const uint32_t now = millis();
  portENTER_CRITICAL(&wifiStateMutex);
  const WifiConnection::Action action = wifiConnection.takeAction(now);
  portEXIT_CRITICAL(&wifiStateMutex);
  if (action == WifiConnection::Action::Restart) restartWifiDriver();
  else if (action == WifiConnection::Action::Connect) {
    // Unlike WiFi.begin(), this does not early-return on Arduino 2.0.17's stale
    // WL_CONNECTED status after AUTH_EXPIRE. Association/IP events are truth.
    const esp_err_t result = esp_wifi_connect();
    const uint32_t finishedAt = millis();
    portENTER_CRITICAL(&wifiStateMutex);
    wifiConnection.connectResult(finishedAt, result, result == ESP_ERR_WIFI_STATE);
    portEXIT_CRITICAL(&wifiStateMutex);
  }
  const bool connected = wifiReady();
  if (connected != wasConnected) {
    wasConnected = connected;
    phoneOnline = false; phoneReady = false; lastHealth = millis() - HEALTH_INTERVAL_MS;
    if (connected && !companionMode) configTime(0, 0, "pool.ntp.org", "time.google.com");
    if (!recording && !busy) draw();
  }
}

void put16(uint8_t *p, uint16_t n) { p[0] = n & 255; p[1] = n >> 8; }
void put32(uint8_t *p, uint32_t n) { for (int i = 0; i < 4; ++i) p[i] = (n >> (8 * i)) & 255; }
void wav(uint8_t *h, uint32_t bytes) {
  memcpy(h, "RIFF", 4); put32(h + 4, bytes + 36); memcpy(h + 8, "WAVEfmt ", 8); put32(h + 16, 16);
  put16(h + 20, 1); put16(h + 22, 1); put32(h + 24, RATE); put32(h + 28, RATE * 2);
  put16(h + 32, 2); put16(h + 34, 16); memcpy(h + 36, "data", 4); put32(h + 40, bytes);
}
// HTTPClient handles chunk framing, while this sink bounds all decoded bodies.
class ReplyBuffer : public Stream {
 public:
  explicit ReplyBuffer(String &out) : out_(out) { out_ = ""; out_.reserve(1024); }
  int available() override { return 0; }
  int read() override { return -1; }
  int peek() override { return -1; }
  void flush() override {}
  size_t write(uint8_t byte) override { return write(&byte, 1); }
  size_t write(const uint8_t *data, size_t count) override {
    if (count > MAX_REPLY - out_.length()) { overflow = true; setWriteError(); return 0; }
    if (!out_.concat(reinterpret_cast<const char *>(data), unsigned(count))) { overflow = true; setWriteError(); return 0; }
    return count;
  }
  bool overflow = false;
 private:
  String &out_;
};
void setStage(JobStage stage) {
  xSemaphoreTake(workerMutex, portMAX_DELAY); worker.stage = stage; xSemaphoreGive(workerMutex);
}
void finishWorker(bool success, const String &heading, const String &text, bool ready = false, const String &id = "") {
  xSemaphoreTake(workerMutex, portMAX_DELAY);
  worker.success = success; worker.heading = heading; worker.result = text; worker.ready = ready; worker.identifier = id; worker.finished = true;
  xSemaphoreGive(workerMutex);
}
bool bluetoothReadExact(uint32_t generation, uint8_t *output, size_t count,
                        uint32_t started, uint32_t timeout, String &detail) {
  size_t offset = 0;
  while (offset < count) {
    if (cancelWorker.load() || millis() - started >= timeout) {
      detail = cancelWorker.load() ? "Cancelled" : "Bluetooth frame timed out";
      bluetooth.disconnect(generation); return false;
    }
    const int received = bluetooth.read(generation, output + offset, min(size_t(512), count - offset));
    if (received < 0) { detail = "Bluetooth disconnected. Reconnect in the app."; return false; }
    if (!received) vTaskDelay(pdMS_TO_TICKS(5));
    else offset += size_t(received);
  }
  return true;
}
bool bluetoothReadHeader(uint32_t generation, JsonDocument &doc, uint32_t started, uint32_t timeout, String &detail) {
  helpermicbt::HeaderAccumulator header;
  uint8_t chunk[128];
  while (!header.ready() && !header.failed()) {
    const size_t count = min(header.wanted(), sizeof(chunk));
    if (!bluetoothReadExact(generation, chunk, count, started, timeout, detail)) return false;
    if (header.consume(chunk, count) != count) { detail = "Invalid Bluetooth header boundary"; break; }
  }
  if (!header.ready() || !helpermicbt::validHeaderText(header.data(), header.length()) ||
      deserializeJson(doc, header.data(), header.length()) || !doc.is<JsonObject>()) {
    detail = "Invalid Bluetooth frame header"; bluetooth.disconnect(generation); return false;
  }
  return true;
}
bool bluetoothJsonString(JsonVariantConst value, const char *expected) {
  if (!value.is<const char *>()) return false;
  const JsonString text = value.as<JsonString>();
  const size_t size = strlen(expected);
  return text.size() == size && memcmp(text.c_str(), expected, size) == 0;
}
bool bluetoothWriteHeader(uint32_t generation, const JsonDocument &doc,
                          uint32_t started, uint32_t timeout, String &detail) {
  String header;
  const size_t expected = measureJson(doc);
  if (doc.overflowed() || expected == 0 || expected > helpermicbt::HeaderMax ||
      serializeJson(doc, header) != expected || header.length() != expected) {
    detail = "Bluetooth header allocation failed"; bluetooth.disconnect(generation); return false;
  }
  uint8_t prefix[4];
  if (!helpermicbt::encodeHeaderLength(uint32_t(expected), prefix) ||
      !bluetooth.write(generation, prefix, sizeof(prefix), started, timeout, &cancelWorker) ||
      !bluetooth.write(generation, reinterpret_cast<const uint8_t *>(header.c_str()), header.length(), started, timeout, &cancelWorker)) {
    detail = cancelWorker.load() ? "Cancelled" : "Bluetooth send failed. Reconnect in the app.";
    bluetooth.disconnect(generation); return false;
  }
  return true;
}
bool bluetoothHexId(const String &id) {
  if (id.length() != 32) return false;
  for (size_t i = 0; i < id.length(); ++i)
    if (!((id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f'))) return false;
  return true;
}
bool bluetoothRoute(const String &path, const char *method, const String &contentType, size_t count) {
  if (!strcmp(method, "GET") && count == 0 && contentType.isEmpty())
    return path == "/v1/health" || path == "/v1/inbox" || path == "/v1/notes" || path == "/v1/chats" ||
        (path.startsWith("/v1/notes/") && bluetoothHexId(path.substring(10))) ||
        (path.startsWith("/v1/jobs/") && bluetoothHexId(path.substring(9)));
  if (strcmp(method, "POST")) return false;
  if (path == "/v1/jobs") return contentType == "audio/wav" && count >= 44 && count <= helpermicbt::RequestBodyMax;
  if (count != 0 || !contentType.isEmpty()) return false;
  if (path == "/v1/chats/new" || path == "/v1/chats/resume" || path == "/v1/chats/quick") return true;
  if (path.startsWith("/v1/chats/") && path.endsWith("/select") &&
      path.length() == 49 && bluetoothHexId(path.substring(10,42))) return true;
  return path.startsWith("/v1/inbox/") && path.endsWith("/ack") &&
      path.length() == 46 && bluetoothHexId(path.substring(10, 42));
}
bool bluetoothHandshake(uint32_t generation, const String &savedToken, String &detail);
bool requestBluetooth(const String &path, const char *method, const String &contentType,
                      uint8_t *data, size_t count, String &response, String &detail, int &status) {
  auto connection = bluetooth.snapshot();
  // An accepted recording may be polling while the phone reconnects. Let its
  // existing worker authenticate that fresh stream; never replay the WAV POST.
  if (connection.connected && !connection.authenticated) {
    if (!bluetoothHandshake(connection.generation, phoneToken, detail)) return false;
    connection = bluetooth.snapshot();
  }
  const uint32_t generation = connection.generation;
  if (!connection.authenticated || !bluetoothRoute(path, method, contentType, count)) {
    detail = "Bluetooth link unavailable or invalid request. Connect in the app."; return false;
  }
  const uint32_t id = bluetooth.beginRequest(generation);
  if (!id) { detail = "Bluetooth session must reconnect"; bluetooth.disconnect(generation); return false; }
  const uint32_t started = millis();
  constexpr uint32_t timeout = 90000;
  JsonDocument header;
  header["v"] = 1; header["type"] = "request"; header["id"] = id;
  header["method"] = method; header["path"] = path; header["content_type"] = contentType; header["length"] = count;
  if (!bluetoothWriteHeader(generation, header, started, timeout, detail) ||
      (count && !bluetooth.write(generation, data, count, started, timeout, &cancelWorker))) {
    if (detail.isEmpty()) detail = "Bluetooth upload failed. Check phone history before recording again.";
    bluetooth.disconnect(generation); return false;
  }
  header.clear();
  if (!bluetoothReadHeader(generation, header, started, timeout, detail)) { bluetooth.disconnect(generation); return false; }
  if (!header["v"].is<uint32_t>() || !header["id"].is<uint32_t>() || !header["length"].is<uint32_t>() ||
      !header["status"].is<uint32_t>() || !bluetoothJsonString(header["type"], "response") ||
      !bluetoothJsonString(header["content_type"], "application/json") ||
      !helpermicbt::validResponse(header["v"].as<uint32_t>(), header["id"].as<uint32_t>(), header["length"].as<uint32_t>(),
          header["status"].as<uint32_t>(), id, "application/json")) {
    detail = "Invalid Bluetooth response or request ID"; bluetooth.disconnect(generation); return false;
  }
  const size_t length = header["length"].as<uint32_t>();
  status = header["status"].as<int>(); response = "";
  if (length && !response.reserve(length)) { detail = "Response memory unavailable"; bluetooth.disconnect(generation); return false; }
  uint8_t chunk[512];
  for (size_t offset = 0; offset < length;) {
    const size_t take = min(sizeof(chunk), length - offset);
    if (!bluetoothReadExact(generation, chunk, take, started, timeout, detail) ||
        !response.concat(reinterpret_cast<const char *>(chunk), unsigned(take))) {
      if (detail.isEmpty()) detail = "Response memory unavailable";
      bluetooth.disconnect(generation); return false;
    }
    offset += take;
  }
  JsonDocument body;
  if (length && (!helpermicbt::validJsonObjectText(response.c_str(), response.length(), helpermicbt::ResponseBodyMax) || deserializeJson(body, response))) {
    detail = "Invalid Bluetooth response JSON"; bluetooth.disconnect(generation); return false;
  }
  if (!bluetooth.finishResponse(generation, id)) {
    detail = "Bluetooth session changed during response"; bluetooth.disconnect(generation); return false;
  }
  if (status < 200 || status >= 300) {
    if (body["error"].is<const char *>()) detail = body["error"].as<String>();
    if (detail.isEmpty()) detail = "Check recognition/API settings in the phone app.";
    detail = "Phone " + String(status) + "\n" + detail;
    return false;
  }
  return true;
}

bool bluetoothHandshake(uint32_t generation, const String &savedToken, String &detail) {
  const auto connection = bluetooth.snapshot();
  if (!connection.connected || connection.generation != generation) { detail = "Phone disconnected"; return false; }
  const uint32_t started = connection.connectedAt;
  constexpr uint32_t timeout = 20000;
  JsonDocument header;
  if (!bluetoothReadHeader(generation, header, started, timeout, detail) ||
      !header["v"].is<uint32_t>() || !header["id"].is<uint32_t>() || !header["length"].is<uint32_t>() ||
      !bluetoothJsonString(header["type"], "hello") || !header["token"].is<const char *>() ||
      !helpermicbt::validHello(header["v"].as<uint32_t>(), header["id"].as<uint32_t>(), header["length"].as<uint32_t>(),
          header["token"].as<JsonString>().c_str(), header["token"].as<JsonString>().size())) {
    bluetooth.disconnect(generation); if (detail.isEmpty()) detail = "Invalid Bluetooth handshake"; return false;
  }
  const String supplied = header["token"].as<String>();
  const auto current = bluetooth.snapshot();
  const bool physicalSetup = current.connected && current.generation == generation && current.pairing;
  const auto decision = helpermicbt::tokenDecision(savedToken.c_str(), savedToken.length(), supplied.c_str(), supplied.length(), physicalSetup);
  bool accepted = decision != helpermicbt::TokenDecision::Reject;
  if (!accepted) detail = "Hold B for Bluetooth setup";
  if (accepted && physicalSetup) {
    // Preferences and shared config Strings are main-task-owned. Request the
    // atomic NVS update and wait within this connection's handshake deadline.
    xSemaphoreTake(workerMutex, portMAX_DELAY);
    worker.identifier = supplied; worker.saveBluetooth = true;
    worker.saveComplete = false; worker.saveSuccess = false;
    xSemaphoreGive(workerMutex);
    bool complete = false;
    while (millis() - started < timeout && !cancelWorker.load()) {
      const auto live = bluetooth.snapshot();
      if (!live.connected || live.generation != generation) break;
      xSemaphoreTake(workerMutex, portMAX_DELAY);
      complete = worker.saveComplete;
      if (complete) accepted = worker.saveSuccess;
      xSemaphoreGive(workerMutex);
      if (complete) break;
      vTaskDelay(pdMS_TO_TICKS(5));
    }
    if (!complete) { bluetooth.disconnect(generation); detail = "Bluetooth setup interrupted"; return false; }
    if (!accepted) detail = "Could not save pairing. Hold B and retry.";
  }
  header.clear();
  header["v"] = 1; header["type"] = "hello_ack"; header["id"] = 0; header["length"] = 0; header["ok"] = accepted;
  if (accepted) {
    header["device"] = "HelperMic"; header["version"] = VERSION; header["device_id"] = bluetoothAddress;
  } else header["error"] = detail;
  if (!bluetoothWriteHeader(generation, header, started, timeout, detail) || !accepted || !bluetooth.authorize(generation)) {
    bluetooth.disconnect(generation);
    if (detail.isEmpty()) detail = "Bluetooth handshake failed"; return false;
  }
  return true;
}

bool requestHttp(const String &url, const String &auth, const char *method, const String &contentType,
                 uint8_t *data, size_t count, String &response, String &detail, int &status,
                 uint16_t timeout = 10000, bool useExtraCA = false) {
  if (cancelWorker.load()) { detail = "Cancelled"; return false; }
  if (url.startsWith("bt://phone/")) return requestBluetooth(url.substring(10), method, contentType, data, count, response, detail, status);
  if (!wifiReady()) { detail = "Wi-Fi offline. Enable the phone hotspot (2.4 GHz). The stick retries every 10 seconds."; return false; }
  const bool secure = url.startsWith("https://");
  if (!secure && !url.startsWith("http://")) { detail = "Invalid HTTP/HTTPS API URL"; return false; }
  if (secure && time(nullptr) < 1700000000) {
    setStage(JobStage::Connecting); configTime(0, 0, "pool.ntp.org", "time.google.com");
    const uint32_t start = millis();
    while (time(nullptr) < 1700000000 && millis() - start < 12000 && !cancelWorker.load()) vTaskDelay(pdMS_TO_TICKS(100));
    if (cancelWorker.load()) { detail = "Cancelled"; return false; }
    if (time(nullptr) < 1700000000) { detail = "Secure clock sync failed. Check internet and NTP."; return false; }
  }
  WiFiClient plain;
  WiFiClientSecure tls;
  String roots;
  if (secure) { roots = String(ROOTS) + (useExtraCA ? "\n" + extraCA : ""); tls.setCACert(roots.c_str()); tls.setHandshakeTimeout(15); }
  WiFiClient &client = secure ? static_cast<WiFiClient &>(tls) : plain;
  HTTPClient http; http.setConnectTimeout(3500); http.setTimeout(timeout);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if (!http.begin(client, url)) { detail = "Invalid URL"; return false; }
  if (auth.length()) http.addHeader("Authorization", "Bearer " + auth);
  http.addHeader("X-HelperMic-Device", WiFi.macAddress());
  if (contentType.length()) http.addHeader("Content-Type", contentType);
  if (String(method) == "POST" && count == 0) http.addHeader("Content-Length", "0");
  status = String(method) == "GET" ? http.GET() : http.POST(data, count);
  bool readOk = true;
  if (status > 0) {
    if (http.getSize() > int(MAX_REPLY)) { readOk = false; detail = "Server reply is too large"; }
    else {
      ReplyBuffer sink(response);
      const int result = http.writeToStream(&sink);
      if (result < 0 || sink.overflow) { readOk = false; detail = sink.overflow ? "Server reply is too large" : "Incomplete server reply"; }
    }
  }
  http.end();
  if (cancelWorker.load()) { detail = "Cancelled"; return false; }
  if (!readOk) return false;
  if (status < 200 || status >= 300) {
    if (status > 0) {
      JsonDocument doc;
      if (!deserializeJson(doc, response)) {
        if (doc["error"].is<const char *>()) detail = doc["error"].as<String>();
        else if (doc["error"]["message"].is<const char *>()) detail = doc["error"]["message"].as<String>();
        else if (doc["message"].is<const char *>()) detail = doc["message"].as<String>();
      }
    } else detail = HTTPClient::errorToString(status);
    if (detail.isEmpty()) detail = "Check address, app service, API key and model.";
    detail = "HTTP " + String(status) + "\n" + detail;
    return false;
  }
  return true;
}
String phoneBase() { return bluetoothMode ? "bt://phone" : "http://" + WiFi.gatewayIP().toString() + ":" + String(phonePort); }
bool validJobId(const String &id) {
  if (id.isEmpty() || id.length() > 80) return false;
  for (size_t i = 0; i < id.length(); ++i) {
    const char c = id[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' || c == '_')) return false;
  }
  return true;
}
void performPhoneRecording() {
  setStage(JobStage::Uploading);
  String response, detail; int status = 0;
  uint8_t *body = storage + HEADROOM - 44; wav(body, used * 2);
  // The POST is deliberately never retried automatically: it could create a
  // duplicate paid AI request if the original response was lost.
  if (!requestHttp(phoneBase() + "/v1/jobs", phoneToken, "POST", "audio/wav", body, used * 2 + 44, response, detail, status, 20000)) {
    finishWorker(false, "PHONE ERROR", detail); return;
  }
  JsonDocument doc;
  if (status != 202 || deserializeJson(doc, response)) { finishWorker(false, "PHONE ERROR", "Invalid job acknowledgement"); return; }
  const String id = doc["id"] | "";
  if (!validJobId(id)) { finishWorker(false, "PHONE ERROR", "Invalid job ID"); return; }
  const String route = "/v1/jobs/" + id;
  const uint32_t started = millis(); int consecutiveErrors = 0;
  while (millis() - started < 300000 && !cancelWorker.load()) {
    vTaskDelay(pdMS_TO_TICKS(1000)); response = ""; detail = ""; status = 0;
    if (!requestHttp(phoneBase() + route, phoneToken, "GET", "", nullptr, 0, response, detail, status, 6000)) {
      if (cancelWorker.load()) break;
      // Let the main loop's 10-second Wi-Fi reconnection recover an accepted
      // job. Polling is safe to retry; submitting the WAV again is not.
      if (!phoneLinkReady()) { setStage(JobStage::Connecting); continue; }
      if ((status > 0 && status < 500) || ++consecutiveErrors >= 5) { finishWorker(false, "PHONE ERROR", detail); return; }
      continue;
    }
    consecutiveErrors = 0; doc.clear();
    if (deserializeJson(doc, response)) { finishWorker(false, "PHONE ERROR", "Invalid job result JSON"); return; }
    const String state = doc["status"] | "";
    if (state == "done") {
      String text = doc["answer"] | "";
      const bool answer = text.length() > 0;
      if (!answer) text = doc["transcript"] | "";
      text.trim();
      if (text.isEmpty()) finishWorker(false, "NO SPEECH", "No speech detected. Speak closer to the microphone.");
      else finishWorker(true, answer ? "AI ANSWER" : "TRANSCRIPT", text);
      return;
    }
    if (state == "error") {
      const String why = doc["error"] | "Phone processing failed";
      finishWorker(false, "PHONE ERROR", why); return;
    }
    if (state == "queued") setStage(JobStage::Queued);
    else if (state == "transcribing") setStage(JobStage::Transcribing);
    else if (state == "thinking") setStage(JobStage::Thinking);
    else { finishWorker(false, "PHONE ERROR", "Unknown job state. Update both app and firmware."); return; }
  }
  finishWorker(false, cancelWorker.load() ? "CANCELLED" : "TIMEOUT", cancelWorker.load() ? "Cancelled on stick. Check history in the app." : "Phone processing exceeded 5 minutes. Check the app.");
}
void performChatsList() {
  String response, detail; int status = 0;
  if (!requestHttp(phoneBase() + "/v1/chats", phoneToken, "GET", "", nullptr, 0, response, detail, status, 7000)) {
    finishWorker(false, "CHATS", detail); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc["chats"].is<JsonArray>() || doc["chats"].as<JsonArray>().size() > 50) {
    finishWorker(false, "CHATS", "Invalid chats list. Update Android to 0.6.0."); return;
  }
  for (JsonObjectConst item : doc["chats"].as<JsonArrayConst>()) {
    const String id = item["id"] | "", name = item["title"] | "";
    if (!bluetoothHexId(id) || name.isEmpty() || name.length() > 96 || !item["count"].is<unsigned>() || item["count"].as<unsigned>() > 200) {
      finishWorker(false, "CHATS", "Malformed chat entry"); return;
    }
  }
  finishWorker(true, "CHATS", response);
}
void performChatAction(const String &action) {
  String path = "/v1/chats/";
  if (action == "new" || action == "resume" || action == "quick") path += action;
  else if (bluetoothHexId(action)) path += action + "/select";
  else { finishWorker(false, "CHAT", "Invalid chat ID"); return; }
  String response, detail; int status = 0;
  // Never replay a mutating POST: a lost response may have created a chat.
  if (!requestHttp(phoneBase() + path, phoneToken, "POST", "", nullptr, 0, response, detail, status, 7000)) {
    finishWorker(false, "CHAT", detail); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response) ||
      (action == "quick" ? !(doc["quick"] | false) :
       (!bluetoothHexId(String(doc["id"] | "")) || !doc["title"].is<const char*>() ||
        !doc["question"].is<const char*>() || !doc["answer"].is<const char*>()))) {
    finishWorker(false, "CHAT", "Invalid phone response. Update both devices."); return;
  }
  finishWorker(true, "CHAT", response);
}
void performNotesList() {
  String response, detail; int status = 0;
  if (!requestHttp(phoneBase() + "/v1/notes", phoneToken, "GET", "",
                   nullptr, 0, response, detail, status, 7000)) {
    finishWorker(false, "NOTES", detail); return;
  }
  if (status != 200) { finishWorker(false, "NOTES", "Phone refused notes list (HTTP " + String(status) + ")"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc["notes"].is<JsonArray>() ||
      doc["notes"].as<JsonArray>().size() > 80) {
    finishWorker(false, "NOTES", "Invalid notes list from phone"); return;
  }
  for (JsonObjectConst item : doc["notes"].as<JsonArrayConst>()) {
    const String id = item["id"] | "";
    const String title = item["title"] | "";
    if (!bluetoothHexId(id) || title.isEmpty() || title.length() > 100) {
      finishWorker(false, "NOTES", "Malformed note entry"); return;
    }
  }
  finishWorker(true, "NOTES", response);
}
void performNoteDetail(const String &id) {
  if (!bluetoothHexId(id)) { finishWorker(false, "NOTES", "Invalid note ID"); return; }
  String response, detail; int status = 0;
  if (!requestHttp(phoneBase() + "/v1/notes/" + id, phoneToken, "GET", "",
                   nullptr, 0, response, detail, status, 7000)) {
    finishWorker(false, "NOTES", detail); return;
  }
  if (status == 404) { finishWorker(false, "NOTES", "Note was deleted on phone. Open notes again."); return; }
  if (status != 200) { finishWorker(false, "NOTES", "Cannot read note (HTTP " + String(status) + ")"); return; }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc["title"].is<const char *>() ||
      !doc["body"].is<const char *>() || !doc["id"].is<const char *>() ||
      String(doc["id"].as<const char *>()) != id) {
    finishWorker(false, "NOTES", "Invalid note text from phone"); return;
  }
  finishWorker(true, "NOTE", response);
}
void performInbox() {
  String response, detail; int status = 0;
  if (!requestHttp(phoneBase() + "/v1/inbox", phoneToken, "GET", "", nullptr, 0, response, detail, status, 3000)) {
    finishWorker(false, "", ""); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response) || !doc.is<JsonObject>()) { finishWorker(false, "", ""); return; }
  if (doc["job"].isNull()) { finishWorker(true, "", ""); return; }
  const String id = doc["job"]["id"] | "";
  const String state = doc["job"]["status"] | "";
  if (!validJobId(id) || (state != "done" && state != "error")) { finishWorker(false, "", ""); return; }
  String text, heading;
  if (state == "error") { text = doc["job"]["error"] | "Phone processing failed"; heading = "PHONE ERROR"; }
  else {
    text = doc["job"]["answer"] | "";
    heading = text.length() ? "AI ANSWER" : "TRANSCRIPT";
    if (text.isEmpty()) text = doc["job"]["transcript"] | "";
    text.trim();
    if (text.isEmpty()) { text = "No speech detected. Check the phone app."; heading = "NO SPEECH"; }
  }
  finishWorker(true, heading, text, false, id);
}
void performAcknowledgement(const String &id) {
  String response, detail; int status = 0;
  const bool ok = validJobId(id) && requestHttp(phoneBase() + "/v1/inbox/" + id + "/ack", phoneToken,
      "POST", "", nullptr, 0, response, detail, status, 3000);
  finishWorker(ok, "", "", false, id);
}
void performDirectRecording() {
  setStage(JobStage::Uploading);
  const String boundary = "HelperMic_" + String(esp_random(), HEX) + String(esp_random(), HEX);
  const String head = "--" + boundary + "\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n" + stt
      + "\r\n--" + boundary + "\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\nru"
      + "\r\n--" + boundary + "\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  const String tail = "\r\n--" + boundary + "--\r\n";
  if (head.length() + 44 > HEADROOM || tail.length() > 64) { finishWorker(false, "API ERROR", "Upload header too large"); return; }
  uint8_t *body = storage + HEADROOM - 44 - head.length();
  memcpy(body, head.c_str(), head.length()); wav(storage + HEADROOM - 44, used * 2);
  memcpy(storage + HEADROOM + used * 2, tail.c_str(), tail.length());
  String response, detail; int status = 0;
  if (!requestHttp(base + "/audio/transcriptions", key, "POST", "multipart/form-data; boundary=" + boundary, body,
                   head.length() + 44 + used * 2 + tail.length(), response, detail, status, 60000, true)) {
    finishWorker(false, "API ERROR", detail); return;
  }
  JsonDocument doc;
  if (deserializeJson(doc, response)) { finishWorker(false, "API ERROR", "Invalid transcription JSON"); return; }
  String transcript = doc["text"] | ""; transcript.trim();
  if (transcript.isEmpty()) { finishWorker(false, "NO SPEECH", "No speech detected"); return; }
  if (!answerAI) { finishWorker(true, "TRANSCRIPT", transcript); return; }
  setStage(JobStage::Thinking);
  doc.clear(); doc["model"] = chatModel; doc["max_tokens"] = 512; doc["stream"] = false;
  doc["messages"][0]["role"] = "system";
  doc["messages"][0]["content"] = "Отвечай на русском. Кратко, по делу, без вступления. Сохраняй важные факты, формулы и необходимые шаги. Короткие абзацы, обычный текст, без таблиц и Markdown. До 700 символов.";
  doc["messages"][1]["role"] = "user"; doc["messages"][1]["content"] = transcript;
  String payload; serializeJson(doc, payload); response = ""; detail = "";
  if (!requestHttp(base + "/chat/completions", key, "POST", "application/json", reinterpret_cast<uint8_t *>(const_cast<char *>(payload.c_str())), payload.length(), response, detail, status, 60000, true)) {
    finishWorker(false, "API ERROR", detail); return;
  }
  doc.clear();
  if (deserializeJson(doc, response)) { finishWorker(false, "API ERROR", "Invalid AI JSON"); return; }
  String answer = doc["choices"][0]["message"]["content"] | ""; answer.trim();
  if (answer.isEmpty()) finishWorker(false, "API ERROR", "AI returned no text");
  else finishWorker(true, "AI ANSWER", answer);
}
void workerTask(void *) {
  // FreeRTOS task deletion does not unwind C++ locals. End their scope first.
  {
    xSemaphoreTake(workerMutex, portMAX_DELAY);
    const JobKind kind = worker.kind; const String id = worker.identifier; const uint32_t generation = worker.generation;
    xSemaphoreGive(workerMutex);
    if (kind == JobKind::Pairing) {
      JsonDocument json; json["protocol"] = 1; json["pin"] = pairPin;
      json["token"] = phoneToken; json["device_id"] = WiFi.macAddress();
      String payload, response, detail; int status = 0; serializeJson(json, payload);
      const bool ok = requestHttp(phoneBase() + "/v1/pair", "", "POST", "application/json",
          reinterpret_cast<uint8_t *>(const_cast<char *>(payload.c_str())), payload.length(),
          response, detail, status, 3500);
      if (ok) {
        JsonDocument reply;
        finishWorker(!deserializeJson(reply, response) && (reply["ok"] | false), "", "");
      } else finishWorker(false, "", "");
    } else if (kind == JobKind::BluetoothHello) {
      String detail;
      const bool ok = bluetoothHandshake(generation, id, detail);
      finishWorker(ok, "BLUETOOTH", detail);
    }
    else if (kind == JobKind::Health) {
      String response, detail; int status = 0;
      bool ok = requestHttp(phoneBase() + "/v1/health", phoneToken, "GET", "", nullptr, 0, response, detail, status, 3000);
      JsonDocument doc;
      if (ok) ok = !deserializeJson(doc, response) && doc["protocol"].as<int>() == 1;
      finishWorker(ok, "", ok ? String(doc["chatTitle"] | "") : String(""), ok && (doc["ready"] | false));
    } else if (kind == JobKind::NotesList) performNotesList();
    else if (kind == JobKind::NoteDetail) performNoteDetail(id);
    else if (kind == JobKind::ChatsList) performChatsList();
    else if (kind == JobKind::ChatAction) performChatAction(id);
    else if (kind == JobKind::Inbox) performInbox();
    else if (kind == JobKind::Acknowledge) performAcknowledgement(id);
    else if (companionMode) performPhoneRecording();
    else performDirectRecording();
  }
  vTaskDelete(nullptr);
}
bool workerActive() {
  xSemaphoreTake(workerMutex, portMAX_DELAY); const bool active = worker.active; xSemaphoreGive(workerMutex); return active;
}
void startWorker(JobKind kind, const String &id = "") {
  cancelWorker.store(false);
  xSemaphoreTake(workerMutex, portMAX_DELAY);
  worker.active = true; worker.finished = false; worker.success = false; worker.ready = false;
  worker.kind = kind; worker.stage = JobStage::Uploading; worker.result = ""; worker.heading = ""; worker.identifier = id;
  worker.generation = bluetooth.snapshot().generation;
  worker.saveBluetooth = worker.saveComplete = worker.saveSuccess = false;
  xSemaphoreGive(workerMutex);
  if (xTaskCreate(workerTask, "helpermic-net", 16384, nullptr, 1, nullptr) != pdPASS)
    finishWorker(false, "MEMORY ERROR", "Could not start network worker. Restart the stick.");
}
void openNotesMenu(bool refresh = true) {
  if (!companionMode || !phoneLinkReady()) {
    notesMenu = false; notesViewing = false;
    showResult("NOTES OFFLINE", "Enable the HelperMic Bluetooth link on your phone.");
    return;
  }
  notesMenu = true; mainMenu = chatsMenu = false; busy = false;
  lastShortM5 = 0;
  if (refresh) {
    selectedNote = 0; notesLoading = true; phoneNotes.clear();
    if (workerActive()) { pendingNotesMenu = true; draw(); return; }
    startWorker(JobKind::NotesList);
  }
  draw();
}
void openSelectedNote() {
  if (notesLoading || phoneNotes.empty() || workerActive() || selectedNote >= phoneNotes.size()) return;
  const String id = phoneNotes[selectedNote].id;
  notesMenu = false; notesViewing = false;
  working("OPENING NOTE", "Reading text from phone...");
  startWorker(JobKind::NoteDetail, id);
}

void openMainMenu() {
  if (recording || busy || configuring || wifiMenu) return;
  mainMenu = true; chatsMenu = notesMenu = false; chatsLoading = notesLoading = false;
  selectedMenu = 0; menuError = ""; lastShortM5 = 0; aHeld = bHeld = false;
  phoneChats.clear();
  draw();
}
void closeMainMenu() {
  mainMenu = chatsMenu = notesMenu = false; chatsLoading = notesLoading = pendingNotesMenu = false;
  lastShortM5 = 0; aHeld = bHeld = false; menuError = ""; phoneChats.clear();
  draw();
}
bool canOpenPhoneMenu() {
  if (!companionMode || !phoneLinkReady() || (!bluetoothMode && !pairedWithPhone)) {
    menuError = "Connect HelperMic phone"; draw(); return false;
  }
  if (workerActive()) { menuError = "Link busy - press M5 again"; draw(); return false; }
  return true;
}
void openChatsMenu() {
  if (!canOpenPhoneMenu()) return;
  mainMenu = false; chatsMenu = true; chatsLoading = true; menuError = "";
  selectedChat = 0; phoneChats.clear();
  startWorker(JobKind::ChatsList); draw();
}
void chooseChatAction(const String &action) {
  if (!canOpenPhoneMenu()) return;
  mainMenu = chatsMenu = notesMenu = notesViewing = false;
  chatsLoading = notesLoading = pendingNotesMenu = false; menuError = "";
  phoneChats.clear(); lastShortM5 = 0;
  working("PHONE CHAT", "Reading chat from phone...");
  startWorker(JobKind::ChatAction, action);
}
void chooseMainMenuItem() {
  menuError = "";
  switch (selectedMenu) {
    case 0: chooseChatAction("resume"); break;
    case 1: chooseChatAction("new"); break;
    case 2: openChatsMenu(); break;
    case 3: chooseChatAction("quick"); break;
    case 4: if (canOpenPhoneMenu()) openNotesMenu(true); break;
    case 5: if (workerActive()) { menuError = "Link busy - press M5 again"; draw(); }
            else openWifiMenu(); break;
    default: closeMainMenu(); break;
  }
}
void serviceWorker() {
  bool finished, success, ready; JobKind kind; JobStage stage; String result, heading, id;
  xSemaphoreTake(workerMutex, portMAX_DELAY);
  if (!worker.active) { xSemaphoreGive(workerMutex); return; }
  finished = worker.finished; kind = worker.kind; stage = worker.stage;
  success = worker.success; ready = worker.ready;
  const bool saveBluetooth = !finished && kind == JobKind::BluetoothHello && worker.saveBluetooth;
  const uint32_t generation = worker.generation;
  if (saveBluetooth) { id = worker.identifier; worker.saveBluetooth = false; }
  if (finished) { result = worker.result; heading = worker.heading; id = worker.identifier; worker.result = ""; worker.heading = ""; worker.identifier = ""; worker.active = false; }
  xSemaphoreGive(workerMutex);
  if (saveBluetooth) {
    const auto connection = bluetooth.snapshot();
    bool saved = !cancelWorker.load() && connection.connected && connection.generation == generation && connection.pairing && validToken(id);
    if (saved) {
      JsonDocument config;
      config["transport"] = "bluetooth"; config["ssid"] = ssid; config["password"] = password;
      config["token"] = id; config["phone_port"] = phonePort;
      String stored; serializeJson(config, stored);
      saved = !config.overflowed() && stored.length() && stored.length() <= MAX_SETUP_BODY && prefs.putString("phone_cfg", stored) == stored.length();
      if (saved) {
        prefs.remove("wifi_selected"); prefs.remove("local_token"); prefs.remove("paired_phone");
        phoneToken = id; companionMode = true; bluetoothMode = true; pairedWithPhone = true;
        bluetooth.setPairing(false); configuring = false; bluetoothSetup = false;
      }
    }
    xSemaphoreTake(workerMutex, portMAX_DELAY);
    worker.saveSuccess = saved; worker.saveComplete = true;
    xSemaphoreGive(workerMutex);
  }
  if (!finished) {
    if (kind == JobKind::Recording && !pendingSetup) {
      switch (stage) {
        case JobStage::Connecting: title = "CONNECTING"; message = companionMode ? (bluetoothMode ? "Waiting for Bluetooth..." : "Waiting for hotspot...") : "Secure clock / network"; break;
        case JobStage::Uploading: title = "SENDING VOICE"; message = companionMode ? "Sending to phone..." : "Sending to API..."; break;
        case JobStage::Queued: title = "QUEUED"; message = "Waiting for phone..."; break;
        case JobStage::Transcribing: title = "TRANSCRIBING"; message = "Recognizing speech..."; break;
        case JobStage::Thinking: title = "THINKING"; message = "Waiting for AI..."; break;
      }
    }
    return;
  }
  if (pendingWifiMenu) {
    pendingWifiMenu = false; pendingRecording = false; busy = false; openWifiMenu(); return;
  }
  if (pendingSetup) {
    const bool wifi = pendingWifiSetup;
    pendingSetup = false; pendingWifiSetup = false; pendingRecording = false; busy = false;
    if (wifi) startPortal(); else startBluetoothSetup();
    return;
  }
  if (kind == JobKind::BluetoothHello) {
    bluetoothError = success ? "" : result;
    if (success) {
      bluetooth.setPairing(false); configuring = bluetoothSetup = false;
      lastHealth = millis() - HEALTH_INTERVAL_MS; lastInbox = millis() - INBOX_INTERVAL_MS;
    }
    if (pendingRecording) {
      pendingRecording = false;
      if (success) startWorker(JobKind::Recording);
      else showResult("BLUETOOTH", result);
      return;
    }
    if (!recording) draw();
    return;
  }
  if (kind == JobKind::Recording) { showResult(heading, result); return; }
  if (kind == JobKind::ChatsList) {
    chatsLoading = false;
    if (!chatsMenu) return;
    if (!success) { menuError = "Cannot load. Hold B to retry"; draw(); return; }
    JsonDocument doc;
    if (deserializeJson(doc, result) || !doc["chats"].is<JsonArray>()) {
      menuError = "Invalid chat list"; draw(); return;
    }
    phoneChats.clear();
    for (JsonObjectConst item : doc["chats"].as<JsonArrayConst>()) {
      phoneChats.push_back({String(item["id"] | ""), String(item["title"] | ""), item["count"] | 0u});
    }
    selectedChat = 0;
    const String active = doc["active"] | "";
    for (size_t i = 0; i < phoneChats.size(); ++i)
      if (phoneChats[i].id == active) { selectedChat = i; break; }
    menuError = ""; draw(); return;
  }
  if (kind == JobKind::ChatAction) {
    busy = false;
    if (!success) { showResult("CHAT ERROR", result); return; }
    JsonDocument doc;
    if (deserializeJson(doc, result)) { showResult("CHAT ERROR", "Invalid phone response"); return; }
    if (doc["quick"] | false) {
      activeChatTitle = ""; showResult("QUICK REQUEST", "No context. Hold M5 to record.");
      return;
    }
    activeChatTitle = String(doc["title"] | "Chat");
    String q = doc["question"] | "", a = doc["answer"] | "";
    String body = "# " + activeChatTitle;
    if (q.length()) body += "\n\n" + q;
    if (a.length()) body += "\n\n" + a;
    else body += "\n\nHold M5 to record a message.";
    if (doc["truncated"] | false) body += "\n\n[Full answer on phone]";
    showResult("CHAT", body);
    return;
  }
  if (kind == JobKind::NotesList) {
    if (!notesMenu) { notesLoading = false; return; }
    notesLoading = false;
    if (!success) {
      notesMenu = false;
      showResult("NOTES ERROR", result); return;
    }
    JsonDocument doc;
    if (deserializeJson(doc, result) || !doc["notes"].is<JsonArray>()) {
      notesMenu = false; showResult("NOTES ERROR", "Invalid phone response"); return;
    }
    phoneNotes.clear();
    for (JsonObjectConst item : doc["notes"].as<JsonArrayConst>()) {
      phoneNotes.push_back({String(item["id"] | ""), String(item["title"] | "")});
    }
    if (!phoneNotes.empty() && selectedNote >= phoneNotes.size()) selectedNote = 0;
    notesMenu = true; busy = false; draw(); return;
  }
  if (kind == JobKind::NoteDetail) {
    busy = false;
    if (!success) { notesViewing = false; notesMenu = false; showResult("NOTES ERROR", result); return; }
    JsonDocument doc;
    if (deserializeJson(doc, result) || !doc["title"].is<const char *>() || !doc["body"].is<const char *>()) {
      notesMenu = false; notesViewing = false; showResult("NOTES ERROR", "Invalid phone response"); return;
    }
    notesViewing = true; notesMenu = false;
    showResult(String(doc["title"] | "NOTE"), String(doc["body"] | ""));
    return;
  }
  if (kind == JobKind::Pairing && success) {
    if (prefs.putBool("paired_phone", true)) {
      pairedWithPhone = true; pairPin = ""; lastHealth = millis() - HEALTH_INTERVAL_MS;
    }
  }
  if (kind == JobKind::Health) { phoneOnline = success; phoneReady = ready; if (success) activeChatTitle = result; }
  if (pendingNotesMenu && !pendingSetup && !pendingWifiMenu && !recording) {
    pendingNotesMenu = false;
    openNotesMenu(true);
    return;
  }
  if (kind == JobKind::Inbox && success && id.length()) {
    if (id == lastInboxId) pendingAck = id;
    else { pendingInboxId = id; pendingInboxTitle = heading; pendingInboxText = result; }
  }
  if (kind == JobKind::Acknowledge && success && pendingAck == id) pendingAck = "";
  if (pendingRecording) { pendingRecording = false; startWorker(JobKind::Recording); }
  else if (!recording && !resultPage) draw();
}
void serviceInboxDisplay() {
  if (pendingInboxId.isEmpty() || recording || busy || pendingSetup || configuring || mainMenu || chatsMenu || notesMenu || notesViewing) return;
  lastInboxId = pendingInboxId; pendingAck = pendingInboxId; pendingInboxId = "";
  showResult(pendingInboxTitle, pendingInboxText);
  pendingInboxTitle = ""; pendingInboxText = "";
}
void sendRecording() {
  recording = false;
  captureEnabled.store(false, std::memory_order_release);
  // This waits for the capture task to finish; no released buffers are in use
  // by the main task until end() has returned.
  M5.Mic.end();
  M5.Mic.setBufferReleaseCallback(nullptr, nullptr);
  used = captureCompleted.load(std::memory_order_acquire);
  level = 0;
  if (captureFailed.load(std::memory_order_acquire)) {
    error("Microphone buffer queue failed. Try recording again."); return;
  }
  // Suppress start-of-recording mic/DC transient and release-button pop without
  // cropping consonants or changing the normal recording gain.
  const size_t fadeIn = std::min(used, size_t(RATE * 12 / 100));
  for (size_t i = 0; i < fadeIn; ++i) audio[i] = int16_t(int32_t(audio[i]) * int32_t(i) / int32_t(fadeIn));
  const size_t fadeOut = std::min(used / 2, size_t(RATE * 3 / 100));
  for (size_t i = 0; i < fadeOut; ++i) {
    const size_t index = used - fadeOut + i;
    audio[index] = int16_t(int32_t(audio[index]) * int32_t(fadeOut - i - 1) / int32_t(fadeOut));
  }
  if (companionMode && !bluetoothMode && !pairedWithPhone) {
    error("Pair the stick with HelperMic Android. Code: " + pairPin); return;
  }
  if (used < RATE / 4) { error("Recording too short. Hold M5 while speaking."); return; }
  if (!(companionMode ? phoneLinkReady() : wifiReady())) {
    error(bluetoothMode ? "Connect the stick in the HelperMic app over Bluetooth. Hold B for setup." : "Enable the phone hotspot (2.4 GHz). The stick retries every 10 seconds. Hold B for setup."); return;
  }
  working("SENDING VOICE", companionMode ? "Sending to phone..." : "Sending to API...");
  if (workerActive()) pendingRecording = true;
  else startWorker(JobKind::Recording);
}
void beginRecording() {
  mainMenu = chatsMenu = chatsLoading = false; phoneChats.clear(); menuError = "";
  notesMenu = false; notesViewing = false; notesLoading = false; pendingNotesMenu = false;
  lastShortM5 = 0;
  if (busy || pendingSetup) return;
  if (!storage) { error("PSRAM unavailable"); return; }
  if (!M5.Mic.begin()) { error("Microphone failed"); return; }
  used = 0; level = 0;
  captureCompleted.store(0, std::memory_order_relaxed);
  captureReserved.store(CHUNK * 2, std::memory_order_relaxed);
  captureFailed.store(false, std::memory_order_relaxed);
  captureEnabled.store(true, std::memory_order_release);
  M5.Mic.setBufferReleaseCallback(nullptr, onMicrophoneBlock);
  // Prequeue BOTH buffers. The capture task can refill a released slot itself
  // while another request is already in flight; no 20-ms restart gaps.
  if (!M5.Mic.record(audio, CHUNK, RATE) ||
      !M5.Mic.record(audio + CHUNK, CHUNK, RATE)) {
    captureEnabled.store(false, std::memory_order_release);
    M5.Mic.end();
    M5.Mic.setBufferReleaseCallback(nullptr, nullptr);
    error("Microphone could not start continuous recording."); return;
  }
  recording = true; resultPage = false; title = "RECORDING"; draw();
}
void setup() {
  auto cfg = M5.config(); M5.begin(cfg); M5.Display.setRotation(1);
  ui.setColorDepth(16); uiReady = ui.createSprite(240, 135) != nullptr;
  M5.Speaker.end(); M5.Mic.end();
  if (!uiReady) { M5.Display.fillScreen(TFT_BLACK); M5.Display.setTextColor(TFT_WHITE); M5.Display.print("UI memory error. Restart."); return; }
  workerMutex = xSemaphoreCreateMutex();
  if (!workerMutex) { uiReady = false; M5.Display.print("Mutex memory error. Restart."); return; }
  storage = reinterpret_cast<uint8_t *>(heap_caps_malloc(HEADROOM + LIMIT * 2 + 64, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT));
  if (storage) audio = reinterpret_cast<int16_t *>(storage + HEADROOM);
  if (!prefs.begin("helpermic", false)) { error("Settings memory unavailable. Restart the stick."); uiReady = false; return; }
  uint8_t address[6]{};
  if (esp_read_mac(address, ESP_MAC_BT) != ESP_OK) { error("Bluetooth address unavailable. Restart the stick."); uiReady = false; return; }
  snprintf(bluetoothAddress, sizeof(bluetoothAddress), "%02X:%02X:%02X:%02X:%02X:%02X",
      address[0], address[1], address[2], address[3], address[4], address[5]);
  snprintf(bluetoothName, sizeof(bluetoothName), "HelperMic-%02X%02X%02X", address[3], address[4], address[5]);
  loadConfig(); WiFi.persistent(false); WiFi.setAutoReconnect(false); WiFi.onEvent(wifiEvent); M5.update();
  if (M5.BtnB.isPressed()) startBluetoothSetup();
  else if (bluetoothMode && validToken(phoneToken)) startBluetooth(false);
  else if (ssid.isEmpty() || M5.BtnB.isPressed()) openWifiMenu();
  else startStation();
}
void loop() {
  M5.update();
  if (!uiReady) { delay(100); return; }
  bluetooth.service();
  if (wifiMenu) {
    if (M5.BtnB.wasPressed()) { bStart = millis(); bHeld = true; }
    if (bHeld && M5.BtnB.isPressed() && millis() - bStart >= 1800) {
      bHeld = false; if (!ssid.isEmpty()) startStation(); else scanWifiMenu(); return;
    }
    if (M5.BtnB.wasReleased() && bHeld) {
      bHeld = false; selectedWifiRow = (selectedWifiRow + 1) % (nearby.size() + 5); draw();
    }
    if (M5.BtnA.wasReleased()) { selectWifiMenu(); return; }
    if (millis() - lastDraw >= 1000) draw();
    delay(5); return;
  }
  const auto confirmation = bluetooth.snapshot();
  if (confirmation.confirmation) {
    aHeld = bHeld = false;
    if (M5.BtnA.wasPressed()) bluetooth.confirm(true);
    else if (M5.BtnB.wasPressed()) bluetooth.confirm(false);
    if (millis() - lastDraw >= 150) draw();
    delay(2); return;
  }
  serviceWorker();
  if (bluetoothMode) {
    auto connection = bluetooth.snapshot();
    if (connection.connected && !connection.authenticated && millis() - connection.connectedAt >= 20000) {
      bluetooth.disconnect(connection.generation); connection = bluetooth.snapshot();
    }
    if (connection.authenticated != wasConnected) {
      activeChatTitle = "";
      wasConnected = connection.authenticated; phoneOnline = phoneReady = false;
      lastHealth = millis() - HEALTH_INTERVAL_MS;
      if (!recording && !busy) draw();
    }
    if (connection.connected && !connection.authenticated && !workerActive() && !pendingSetup)
      startWorker(JobKind::BluetoothHello, phoneToken);
  } else serviceWifi();
  if (configuring) {
    if (M5.BtnB.wasPressed()) bHeld = true;
    if (M5.BtnB.wasReleased() && bHeld && !leaveSetupAt && !pendingSetup) {
      bHeld = false;
      if (workerActive()) {
        pendingSetup = true; pendingWifiSetup = bluetoothSetup; cancelWorker.store(true);
        bluetooth.disconnect(bluetooth.snapshot().generation);
      } else if (bluetoothSetup) startPortal();
      else startBluetoothSetup();
      return;
    }
    if (!bluetoothSetup) {
      handleSetupClient();
      if (leaveSetupAt && int32_t(millis() - leaveSetupAt) >= 0) startStation();
    }
    if (millis() - lastDraw >= 1000) draw();
    delay(2); return;
  }
  serviceInboxDisplay();
  if (configuring) return;
  if (mainMenu || chatsMenu) {
    if (M5.BtnB.wasPressed()) { bStart = millis(); bHeld = true; }
    if (bHeld && M5.BtnB.isPressed() && millis() - bStart >= 950) {
      bHeld = false;
      if (chatsMenu) openMainMenu(); else closeMainMenu();
      return;
    }
    if (M5.BtnB.wasReleased() && bHeld) {
      bHeld = false; menuError = "";
      if (mainMenu) selectedMenu = (selectedMenu + 1) % MENU_COUNT;
      else if (!chatsLoading && !phoneChats.empty()) selectedChat = (selectedChat + 1) % phoneChats.size();
      draw();
    }
    if (M5.BtnA.wasReleased()) {
      if (mainMenu) chooseMainMenuItem();
      else if (!chatsLoading && selectedChat < phoneChats.size()) {
        // Copy before chooseChatAction clears the temporary list.
        String id = phoneChats[selectedChat].id; chooseChatAction(id);
      }
      return;
    }
    if (millis() - lastDraw >= 1000) draw();
    delay(5); return;
  }
  if (notesMenu) {
    if (M5.BtnB.wasPressed()) { bStart = millis(); bHeld = true; }
    if (bHeld && M5.BtnB.isPressed() && millis() - bStart >= 950) {
      bHeld = false; notesMenu = false; notesLoading = false; pendingNotesMenu = false;
      openMainMenu(); return;
    }
    if (M5.BtnB.wasReleased() && bHeld) {
      bHeld = false;
      if (!notesLoading && !phoneNotes.empty()) selectedNote = (selectedNote + 1) % phoneNotes.size();
      draw();
    }
    if (M5.BtnA.wasReleased() && !notesLoading) { openSelectedNote(); return; }
    if (millis() - lastDraw >= 1000) draw();
    delay(5); return;
  }
  if (M5.BtnA.wasPressed()) { aStart = millis(); aHeld = !busy; }
  if (M5.BtnB.wasPressed()) { bStart = millis(); bHeld = true; }
  if (recording) {
    const size_t ready = captureCompleted.load(std::memory_order_acquire);
    if (captureFailed.load(std::memory_order_acquire)) { sendRecording(); return; }
    if (!M5.BtnA.isPressed() || ready >= LIMIT) { aHeld = false; sendRecording(); return; }
    if (ready > used) {
      int peak = 0;
      for (size_t i = used; i < ready; ++i) {
        const int v = abs(int(audio[i])); if (v > peak) peak = v;
      }
      used = ready;
      level = 0.65f * level + 0.35f * fminf(30.0f, peak / 350.0f);
    }
    if (millis() - lastDraw >= 60) draw();
    delay(1);
    return;
  }
  if (!busy && aHeld && M5.BtnA.isPressed() && millis() - aStart >= 350) { aHeld = false; beginRecording(); return; }
  if (notesViewing && bHeld && M5.BtnB.isPressed() && millis() - bStart >= 950) {
    bHeld = false; aHeld = false; notesViewing = false; resultPage = false;
    notesMenu = true; notesLoading = false; draw(); return;
  }
  if (bHeld && M5.BtnB.isPressed() && millis() - bStart >= 2500) {
    bHeld = false; aHeld = false; pendingWifiSetup = false;
    if (workerActive()) {
      pendingWifiMenu = true; pendingRecording = false; cancelWorker.store(true);
      bluetooth.disconnect(bluetooth.snapshot().generation);
      working("CANCELLING", "Opening WiFi menu...");
    } else openWifiMenu();
    return;
  }
  if (M5.BtnA.wasReleased() && aHeld) {
    aHeld = false;
    const uint32_t now = millis();
    if (lastShortM5 && now - lastShortM5 <= DOUBLE_CLICK_MS) {
      lastShortM5 = 0;
      openMainMenu();
      return;
    }
    if (lastShortM5 && resultPage && topLine) { --topLine; draw(); }
    lastShortM5 = now;
  }
  // Delay a single scroll until we know this was not the first tap of a
  // double-click. Opening the menu no longer moves the displayed answer.
  if (lastShortM5 && !aHeld && millis() - lastShortM5 > DOUBLE_CLICK_MS) {
    lastShortM5 = 0;
    if (resultPage && topLine) { --topLine; draw(); }
  }
  if (M5.BtnB.wasReleased() && bHeld) { bHeld = false; if (resultPage && visibleResultEnd < lines.size()) { ++topLine; draw(); } }
  if (!busy && !recording && !workerActive() && companionMode && phoneLinkReady()) {
    if (!bluetoothMode && !pairedWithPhone) {
      if (millis() - lastPairAttempt >= 7000) { lastPairAttempt = millis(); startWorker(JobKind::Pairing); }
    } else if (millis() - lastHealth >= HEALTH_INTERVAL_MS) { lastHealth = millis(); startWorker(JobKind::Health); }
    else if (millis() - lastInbox >= INBOX_INTERVAL_MS) {
      lastInbox = millis();
      if (pendingAck.length()) startWorker(JobKind::Acknowledge, pendingAck);
      else startWorker(JobKind::Inbox);
    }
  }
  if (millis() - lastDraw >= (busy ? 60u : 1000u)) draw();
  delay(5);
}
