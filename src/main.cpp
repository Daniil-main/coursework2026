#include <iostream>
#include "../include/httplib.h"
#include "../include/Database.h"
#include <windows.h>
#include "../include/Server.h" 

int main() {
    SetConsoleCP(1251);
    SetConsoleOutputCP(1251);
    setlocale(LC_ALL, "Russian");

    Database db("warehouse.db");
    if (!db.open() || !db.initTables()) {
        std::cout << "Ошибка инициализации БД!" << std::endl;
        return 1;
    }
    db.createDefaultAdmin();

    // Запускаем веб-сервер на порту 8080
    WebServer server(db);
    std::cout << "Сервер запущен! Откройте в браузере: http://localhost:8080" << std::endl;
    server.run();

    return 0;
}