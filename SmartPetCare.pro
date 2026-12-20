QT       += core gui widgets sql network serialport
CONFIG   += console
CONFIG   += c++17

SOURCES += \
    main.cpp \
    connection.cpp \
    gsmartpetcare.cpp \
    service.cpp \
    arduino.cpp

HEADERS += \
    connection.h \
    gsmartpetcare.h \
    service.h \
    arduino.h

FORMS += \
    gsmartpetcare.ui

RESOURCES += \
    resources.qrc

# Règles de déploiement par défaut
qnx: target.path = /tmp/$${TARGET}/bin
else: unix:!android: target.path = /opt/$${TARGET}/bin
!isEmpty(target.path): INSTALLS += target
