idf_component_register(SRCS "camera.cpp" "http_server.cpp" "mqtt.cpp" "sensor.cpp" "app_main.cpp" "wifi.cpp" "main.cpp"
                        INCLUDE_DIRS "."
                        EMBED_TXTFILES "certs/AmazonRootCA1.pem"
                                       "certs/certificate.pem.crt"
                                       "certs/private.pem.key")