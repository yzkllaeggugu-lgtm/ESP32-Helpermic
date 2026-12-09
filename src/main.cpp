#include <Arduino.h>
#include <cmath>
#include <vector>
#include <time.h>
#include <M5Unified.h>
#include <esp_heap_caps.h>
#include <esp_system.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <WebServer.h>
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
constexpr size_t RATE=16000, LIMIT=RATE*30, CHUNK=320, HEADROOM=1024;
constexpr uint16_t BG=0x0841, MUTED=0x94B2, LINE=0x3186, UI_BLUE=0x2DDA, UI_RED=0xFA49;
M5Canvas ui(&M5.Display);
Preferences prefs;
WebServer portal(80);
String ssid, password, base, key, stt, chatModel, extraCA;
String apPassword, message, title="READY";
bool answerAI=false, configuring=false, recording=false, busy=false, resultPage=false;
bool aHeld=false,bHeld=false;
uint32_t aStart=0,bStart=0,lastDraw=0,lastRetry=0;
uint8_t *storage=nullptr;
int16_t *audio=nullptr;
size_t used=0;
float level=0;
std::vector<String> lines;
size_t topLine=0;

void header(){
  ui.fillSprite(BG);
  ui.setFont(&fonts::Font0);ui.setTextSize(1);
  ui.setTextWrap(false,false);ui.setTextColor(MUTED);
  ui.setCursor(10,8);ui.print("HELPERMIC 0.3.2");
  ui.setCursor(122,8);
  ui.setTextColor(WiFi.status()==WL_CONNECTED?0x65CA:MUTED);
  ui.print(WiFi.status()==WL_CONNECTED?"WiFi OK":"WiFi --");
  ui.setTextColor(MUTED);ui.setCursor(202,8);
  ui.printf("%d%%",int(M5.Power.getBatteryLevel()));
  ui.drawFastHLine(10,22,220,LINE);
}
void footer(const char* label){
  ui.setFont(&fonts::Font0);ui.setTextSize(1);ui.setTextColor(MUTED);
  ui.setCursor(10,119);ui.print(label);
}
void draw(){
  header();
  if(configuring){
    ui.setTextColor(UI_BLUE);ui.setCursor(10,31);ui.print("PHONE SETUP");
    ui.setTextColor(TFT_WHITE);ui.setCursor(10,47);ui.print("WiFi: HelperMic-Setup");
    ui.setCursor(10,61);ui.print("Password: "+apPassword);
    ui.setCursor(10,79);ui.setTextSize(2);ui.print("192.168.4.1");
    footer("Open address in browser");
  } else if(resultPage){
    ui.setTextColor(UI_BLUE);ui.setCursor(10,29);ui.print(title);
    ui.setTextColor(MUTED);ui.setCursor(184,29);
    ui.printf("%u/%u",unsigned(topLine+1),unsigned(lines.size()));
    ui.setFont(&fonts::efontCN_12);ui.setTextSize(1);ui.setTextColor(TFT_WHITE);
    for(size_t i=0;i<5&&topLine+i<lines.size();++i){
      ui.setCursor(10,42+i*14);ui.print(lines[topLine+i]);
    }
    footer("M5 up / hold REC   B down");
  } else {
    uint16_t accent=recording?UI_RED:UI_BLUE;
    ui.fillCircle(15,35,4,accent);ui.setTextColor(TFT_WHITE);
    ui.setCursor(25,31);ui.print(title);
    if(busy){
      ui.setCursor(10,49);ui.print(message);
      for(int i=0;i<5;++i){
        int h=6+int(20*(0.5f+0.5f*sinf(i*0.9f+millis()*0.008f)));
        ui.fillRoundRect(87+i*14,81-h/2,7,h,3,UI_BLUE);
      }
      footer("Please wait");
    } else {
      ui.setTextSize(2);ui.setCursor(10,47);ui.printf("%04.1f / 30s",double(used)/RATE);
      for(int i=0;i<36;i++){
        int h=recording?2+int(level*(0.25f+0.75f*fabsf(sinf(i*0.7f+millis()*0.008f)))):2;
        ui.fillRoundRect(12+i*6,84-h/2,3,h,1,accent);
      }
      ui.fillRoundRect(10,103,220,5,2,LINE);
      int w=int(220.0*used/LIMIT);if(w>0)ui.fillRoundRect(10,103,w,5,2,accent);
      footer(recording?"Release M5 to send":"Hold M5: REC   Hold B: setup");
    }
  }
  ui.pushSprite(0,0);lastDraw=millis();
}
void showResult(const String& name,const String& text){
  recording=false;busy=false;resultPage=true;title=name;
  lines.clear();topLine=0;String line,word;
  ui.setFont(&fonts::efontCN_12);ui.setTextSize(1);
  // Wrap only at UTF-8 character boundaries, preferring spaces.
  auto flushWord=[&](){
    if(!word.length())return;
    String joined=line.length()?line+" "+word:word;
    if(ui.textWidth(joined.c_str())<=218){line=joined;word="";return;}
    if(line.length()){lines.push_back(line);line="";}
    for(size_t j=0;j<word.length();){
      unsigned char c=word[j];size_t n=c<0x80?1:c<0xe0?2:c<0xf0?3:4;
      if(j+n>word.length())n=word.length()-j;
      String ch=word.substring(j,j+n);
      if(line.length()&&ui.textWidth((line+ch).c_str())>218){lines.push_back(line);line="";}
      line+=ch;j+=n;
    }
    word="";
  };
  for(size_t i=0;i<text.length()&&i<6000;){
    unsigned char c=text[i];size_t n=c<0x80?1:c<0xe0?2:c<0xf0?3:4;
    if(i+n>text.length()||i+n>6000)break;
    if(c=='\r'||c=='\n'||c==' '||c=='\t'){
      flushWord();
      if(c=='\n'){lines.push_back(line);line="";}
    }else word+=text.substring(i,i+n);
    i+=n;
  }
  flushWord();if(line.length()||lines.empty())lines.push_back(line.length()?line:"(empty)");
  draw();
}
void working(const char* name,const char* detail){
  busy=true;resultPage=false;title=name;message=detail;draw();
}
void error(const String& s){showResult("ERROR",s);}
String escapeHtml(String s){
  s.replace("&","&amp;");s.replace("<","&lt;");s.replace(">","&gt;");
  s.replace("\"","&quot;");s.replace("'","&#39;");return s;
}
bool oneLine(const String& s){return s.indexOf('\r')<0&&s.indexOf('\n')<0;}
void loadConfig(){
  ssid=prefs.getString("ssid","");password=prefs.getString("pass","");
  base=prefs.getString("base","https://api.openai.com/v1");
  key=prefs.getString("key","");stt=prefs.getString("stt","gpt-4o-mini-transcribe");
  chatModel=prefs.getString("chat","gpt-4o-mini");answerAI=prefs.getBool("ai",false);
  extraCA=prefs.getString("ca","");
}
String configPage(){
  String h=R"HTML(<!doctype html><html lang="ru"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>HelperMic Setup</title><style>
  *{box-sizing:border-box}body{background:#0b1019;color:#eef3fb;font:16px system-ui,sans-serif;margin:0 auto;padding:24px;max-width:480px}
  .brand{font-size:12px;letter-spacing:3px;color:#75b9ff;margin-bottom:22px}.counter{font-size:13px;color:#aab8cf;margin:16px 0 8px}.progress{display:flex;gap:6px;margin-bottom:24px}.progress i{height:4px;background:#293448;border-radius:4px;flex:1}.progress i.on{background:#5ca7ff}
  section{background:#151d2a;border:1px solid #293448;border-radius:18px;padding:20px}section[hidden],button[hidden]{display:none}h1{font-size:25px;margin:0 0 8px}p,small{color:#aab8cf;line-height:1.5}label{display:block;color:#b9c9dd;margin-top:18px;font-size:14px}
  input,select,textarea,button{width:100%;padding:13px;margin-top:7px;border-radius:10px;border:1px solid #354354;background:#101722;color:#eef3fb;font:inherit}input:focus,textarea:focus{outline:2px solid #5ca7ff}button{background:#287bde;border:0;font-weight:650;cursor:pointer}.nav{display:flex;gap:10px;margin-top:18px}.back{background:#202b3b}details{margin-top:20px;color:#aab8cf;font-size:13px}summary{cursor:pointer}small{display:block;margin-top:8px}.check{display:flex;align-items:center;gap:10px}.check input{width:auto;margin:0}
  </style></head><body><div class="brand">HELPERMIC / SETUP</div><div class="counter" id="counter">Шаг 1 из 3</div><div class="progress"><i class="on"></i><i></i><i></i></div><form id="form" method="post" action="/save" novalidate><section><h1>Подключение API</h1><p>Куда отправлять голосовые записи?</p>)HTML";
  h+="<label>API-ключ<input name='k' type='password' maxlength='512' autocomplete='off'"+String(key.length()?"":" required")+" placeholder='"+String(key.length()?"Сохранён; пусто — оставить":"Введите API-ключ")+"'></label>";
  h+="<label>IP-адрес или URL API<input name='b' maxlength='250' required autocapitalize='none' spellcheck='false' value='"+escapeHtml(base)+"'></label><small>Например, https://api.openai.com/v1 или http://192.168.1.10:8000/v1. Поддерживаются HTTP и HTTPS. Если указать только IP или домен, по умолчанию используется HTTPS. Для HTTP введи http:// явно.</small>";
  h+="<small>HTTP не шифрует ключ и голосовые записи. Используй его только в доверенной локальной сети.</small><details><summary>Дополнительные настройки HTTPS</summary><label>Корневой сертификат (PEM)<textarea name='ca' rows='4' maxlength='12000'>"+escapeHtml(extraCA)+"</textarea></label><small>Для собственного сервера с частным CA. Сертификат должен соответствовать адресу сервера.</small></details>";
  h+=R"HTML(</section><section hidden><h1>Модель API</h1><p>Укажи название модели распознавания речи.</p>)HTML";
  h+="<label>Модель распознавания<input name='t' maxlength='100' required autocapitalize='none' spellcheck='false' value='"+escapeHtml(stt)+"'></label><small>Например: whisper-1 или gpt-4o-mini-transcribe, если провайдер их поддерживает.</small>";
  h+="<details><summary>Ответы нейросети (необязательно)</summary><label>Режим<select name='ai' id='ai'><option value='0'"+String(answerAI?"":" selected")+">Только распознавание</option><option value='1'"+String(answerAI?" selected":"")+">Распознавание + ответ ИИ</option></select></label><label>Модель ответов<input name='m' maxlength='100' value='"+escapeHtml(chatModel)+"'></label><small>Для ответов используется тот же API-адрес и ключ.</small></details>";
  h+=R"HTML(</section><section hidden><h1>Точка доступа</h1><p>Введи данные раздачи интернета на телефоне. Используй диапазон 2,4 ГГц.</p>)HTML";
  h+="<label>Название Wi-Fi (SSID)<input name='s' maxlength='32' required value='"+escapeHtml(ssid)+"'></label>";
  h+="<label>Пароль точки доступа<input name='p' type='password' maxlength='63' autocomplete='new-password' placeholder='Пусто: прежний пароль для той же сети'></label>";
  h+=R"HTML(<small>После сохранения включи точку доступа телефона, стик подключится автоматически.</small></section><div class="nav"><button type="button" class="back" id="back" hidden>Назад</button><button type="button" id="next">Далее</button><button type="submit" id="save" hidden>Сохранить</button></div></form><script>
  const f=document.getElementById('form'),pages=[...f.querySelectorAll('section')],bars=[...document.querySelectorAll('.progress i')],back=document.getElementById('back'),next=document.getElementById('next'),save=document.getElementById('save');let step=0;
  function show(n){step=n;pages.forEach((p,i)=>p.hidden=i!==n);bars.forEach((b,i)=>b.classList.toggle('on',i<=n));document.getElementById('counter').textContent='Шаг '+(n+1)+' из 3';back.hidden=n===0;next.hidden=n===2;save.hidden=n!==2;window.scrollTo(0,0)}
  function valid(n){for(const x of pages[n].querySelectorAll('input,select,textarea')){if(!x.checkValidity()){if(x.closest('details'))x.closest('details').open=true;show(n);x.reportValidity();return false}}return true}
  back.onclick=()=>show(step-1);next.onclick=()=>{if(valid(step))show(step+1)};f.onsubmit=e=>{if(step<2){e.preventDefault();if(valid(step))show(step+1);return}for(let n=0;n<3;n++)if(!valid(n)){e.preventDefault();return}};
  </script></body></html>)HTML";
  return h;
}
void startPortal(){
  configuring=true;busy=false;recording=false;resultPage=false;
  M5.Mic.end();WiFi.disconnect(false,false);WiFi.mode(WIFI_AP);
  apPassword=String(10000000UL+(esp_random()%90000000UL));
  if(!WiFi.softAP("HelperMic-Setup",apPassword.c_str())){configuring=false;error("Could not start setup WiFi");return;}
  portal.on("/",HTTP_GET,[]{portal.sendHeader("Cache-Control","no-store");portal.send(200,"text/html; charset=utf-8",configPage());});
  portal.on("/save",HTTP_POST,[]{
    String s=portal.arg("s"),p=portal.arg("p"),b=portal.arg("b"),k=portal.arg("k"),t=portal.arg("t"),m=portal.arg("m"),ca=portal.arg("ca");
    b.trim();t.trim();m.trim();k.trim();
    if(b.indexOf("://")<0&&b.length())b="https://"+b;
    while(b.endsWith("/"))b.remove(b.length()-1);
    if(b.endsWith("/audio/transcriptions"))b.remove(b.length()-String("/audio/transcriptions").length());
    bool secure=b.startsWith("https://"), plain=b.startsWith("http://");
    int schemeLen=secure?8:7;
    int hostEnd=b.indexOf('/',schemeLen);
    String host=hostEnd<0?b.substring(schemeLen):b.substring(schemeLen,hostEnd);
    if(hostEnd<0&&(secure||plain))b+="/v1";
    if(!k.length())k=key;if(!p.length()&&s==ssid)p=password;
    bool ai=portal.arg("ai")=="1";
    if(!s.length()||s.length()>32||p.length()>63||(p.length()&&p.length()<8)||(!secure&&!plain)||!host.length()||b.indexOf(' ')>=0||b.indexOf('?')>=0||b.indexOf('#')>=0||b.length()>250||b.indexOf('@')>=0||!oneLine(b)||!k.length()||k.length()>512||!oneLine(k)||!t.length()||t.length()>100||!oneLine(t)||(ai&&!m.length())||m.length()>100||!oneLine(m)||ca.length()>12000){
      portal.send(400,"text/plain; charset=utf-8","Invalid settings. Check SSID, password, HTTP/HTTPS URL, key and model.");return;
    }
    prefs.putString("ssid",s);prefs.putString("pass",p);prefs.putString("base",b);prefs.putString("key",k);
    prefs.putString("stt",t);prefs.putString("chat",m);prefs.putBool("ai",ai);prefs.putString("ca",ca);
    portal.send(200,"text/html; charset=utf-8","<meta charset=utf-8><h2>Сохранено!</h2><p>Включи точку доступа телефона. Стик перезапускается.</p>");
    delay(800);ESP.restart();
  });
  portal.onNotFound([](){portal.sendHeader("Location","http://192.168.4.1/");portal.send(302,"text/plain","");});
  portal.begin();draw();
}
bool connectWiFi(uint32_t limit){
  if(WiFi.status()==WL_CONNECTED)return true;
  WiFi.mode(WIFI_STA);WiFi.setAutoReconnect(true);WiFi.begin(ssid.c_str(),password.c_str());
  uint32_t start=millis();
  while(WiFi.status()!=WL_CONNECTED&&millis()-start<limit){
    M5.update();if(millis()-lastDraw>100)draw();delay(30);
  }
  if(WiFi.status()==WL_CONNECTED){configTime(0,0,"pool.ntp.org","time.google.com");return true;}
  return false;
}
void put16(uint8_t* p,uint16_t n){p[0]=n&255;p[1]=n>>8;}
void put32(uint8_t* p,uint32_t n){for(int i=0;i<4;i++)p[i]=(n>>(8*i))&255;}
void wav(uint8_t* h,uint32_t bytes){
  memcpy(h,"RIFF",4);put32(h+4,bytes+36);memcpy(h+8,"WAVEfmt ",8);put32(h+16,16);
  put16(h+20,1);put16(h+22,1);put32(h+24,RATE);put32(h+28,RATE*2);
  put16(h+32,2);put16(h+34,16);memcpy(h+36,"data",4);put32(h+40,bytes);
}
bool request(const char* route,const String& contentType,uint8_t* data,size_t n,String& response){
  if(!connectWiFi(15000)){error("Wi-Fi offline. Enable your phone hotspot or hold B to configure.");return false;}
  const bool secure=base.startsWith("https://");
  if(!secure&&!base.startsWith("http://")){error("Invalid API protocol");return false;}
  if(secure&&time(nullptr)<1700000000){
    working("CONNECTING","Syncing secure clock");
    configTime(0,0,"pool.ntp.org","time.google.com");uint32_t t=millis();
    while(time(nullptr)<1700000000&&millis()-t<12000){delay(100);if(millis()-lastDraw>100)draw();}
    if(time(nullptr)<1700000000){error("Clock sync failed. Check internet and NTP access.");return false;}
  }
  WiFiClient plainClient;
  WiFiClientSecure tlsClient;
  String roots;
  if(secure){
    roots=String(ROOTS)+"\n"+extraCA;
    tlsClient.setCACert(roots.c_str());tlsClient.setHandshakeTimeout(20);
  }
  WiFiClient& client=secure?static_cast<WiFiClient&>(tlsClient):plainClient;
  HTTPClient http;http.setConnectTimeout(15000);http.setTimeout(60000);
  http.setFollowRedirects(HTTPC_DISABLE_FOLLOW_REDIRECTS);
  if(!http.begin(client,base+route)){error("Invalid API URL");return false;}
  if(key.length())http.addHeader("Authorization","Bearer "+key);
  http.addHeader("Content-Type",contentType);
  int status=http.POST(data,n);
  if(status>0)response=http.getString();
  http.end();
  if(status<200||status>=300){
    String detail;
    if(status>0){JsonDocument j;if(!deserializeJson(j,response))detail=j["error"]["message"]|"";}
    else detail=HTTPClient::errorToString(status);
    if(!detail.length())detail=secure?"Check API URL, TLS certificate, key and model.":"Check API URL, server, key and model.";
    showResult("API ERROR",String("HTTP ")+status+"\n"+detail);return false;
  }
  return true;
}
void sendRecording(){
  recording=false;M5.Mic.end();level=0;
  if(used<RATE/4){error("Recording too short.");return;}
  working("TRANSCRIBING","Uploading voice...");
  String boundary="HelperMic_"+String(esp_random(),HEX)+String(esp_random(),HEX);
  String head="--"+boundary+"\r\nContent-Disposition: form-data; name=\"model\"\r\n\r\n"+stt
    +"\r\n--"+boundary+"\r\nContent-Disposition: form-data; name=\"language\"\r\n\r\nru"
    +"\r\n--"+boundary+"\r\nContent-Disposition: form-data; name=\"file\"; filename=\"voice.wav\"\r\nContent-Type: audio/wav\r\n\r\n";
  String tail="\r\n--"+boundary+"--\r\n";
  if(head.length()+44>HEADROOM||tail.length()>64){error("Upload header too large");return;}
  uint8_t* body=storage+HEADROOM-44-head.length();
  memcpy(body,head.c_str(),head.length());
  wav(storage+HEADROOM-44,used*2);
  memcpy(storage+HEADROOM+used*2,tail.c_str(),tail.length());
  String response;
  if(!request("/audio/transcriptions","multipart/form-data; boundary="+boundary,body,head.length()+44+used*2+tail.length(),response))return;
  JsonDocument doc;
  if(deserializeJson(doc,response)){error("Invalid transcription JSON");return;}
  String transcript=doc["text"]|"";
  transcript.trim();if(!transcript.length()){error("No speech detected");return;}
  if(!answerAI){showResult("TRANSCRIPT",transcript);return;}
  working("THINKING","Waiting for AI...");
  doc.clear();doc["model"]=chatModel;
  doc["messages"][0]["role"]="system";
  doc["messages"][0]["content"]="Отвечай на русском. Кратко, по делу, без вступления. Сохраняй важные факты, формулы и необходимые шаги. Используй короткие абзацы, обычный текст, без таблиц и Markdown. Ответ желательно до 700 символов.";
  doc["messages"][1]["role"]="user";doc["messages"][1]["content"]=transcript;
  String payload;serializeJson(doc,payload);response="";
  if(!request("/chat/completions","application/json",(uint8_t*)payload.c_str(),payload.length(),response))return;
  doc.clear();
  if(deserializeJson(doc,response)){error("Invalid AI response");return;}
  String answer=doc["choices"][0]["message"]["content"]|"";
  if(!answer.length()){error("AI returned no text");return;}
  showResult("AI ANSWER",answer);
}
void beginRecording(){
  if(!storage){error("PSRAM unavailable");return;}
  if(!M5.Mic.begin()){error("Microphone failed");return;}
  used=0;level=0;recording=true;resultPage=false;busy=false;title="RECORDING";draw();
}
void setup(){
  auto cfg=M5.config();M5.begin(cfg);M5.Display.setRotation(1);
  ui.setColorDepth(16);if(!ui.createSprite(240,135)){M5.Display.print("UI memory error");return;}
  M5.Speaker.end();M5.Mic.end();
  storage=(uint8_t*)heap_caps_malloc(HEADROOM+LIMIT*2+64,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(storage)audio=(int16_t*)(storage+HEADROOM);
  prefs.begin("helpermic",false);loadConfig();WiFi.persistent(false);
  M5.update();
  if(!ssid.length()||!key.length()||M5.BtnB.isPressed()){startPortal();return;}
  working("CONNECTING","Phone hotspot");
  if(!connectWiFi(20000)){startPortal();return;}
  busy=false;title="READY";draw();
}
void loop(){
  M5.update();
  if(configuring){portal.handleClient();delay(5);return;}
  if(M5.BtnA.wasPressed()){aStart=millis();aHeld=true;}
  if(M5.BtnB.wasPressed()){bStart=millis();bHeld=true;}
  if(recording){
    if(!M5.BtnA.isPressed()||used+CHUNK>LIMIT){
      aHeld=false;sendRecording();return;
    }
    if(M5.Mic.record(audio+used,CHUNK,RATE)){
      uint32_t t=millis();
      while(M5.Mic.isRecording()&&millis()-t<1000)delay(1);
      if(M5.Mic.isRecording()){M5.Mic.end();error("Microphone timeout");return;}
      used+=CHUNK;
      int peak=0;for(size_t i=used-CHUNK;i<used;i++){int v=abs(int(audio[i]));if(v>peak)peak=v;}
      level=0.65f*level+0.35f*fminf(30.0f,peak/350.0f);
      if(millis()-lastDraw>=60)draw();
    }else{M5.Mic.end();error("Microphone capture failed");}
    return;
  }
  if(aHeld&&M5.BtnA.isPressed()&&millis()-aStart>=350){aHeld=false;beginRecording();return;}
  if(bHeld&&M5.BtnB.isPressed()&&millis()-bStart>=5000){bHeld=false;startPortal();return;}
  if(M5.BtnA.wasReleased()&&aHeld){aHeld=false;if(resultPage&&topLine){--topLine;draw();}}
  if(M5.BtnB.wasReleased()&&bHeld){bHeld=false;if(resultPage&&topLine+5<lines.size()){++topLine;draw();}}
  if(WiFi.status()!=WL_CONNECTED&&millis()-lastRetry>=15000){lastRetry=millis();WiFi.reconnect();}
  if(millis()-lastDraw>=1500)draw();
  delay(5);
}
