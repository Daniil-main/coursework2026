#pragma once
#include "httplib.h"
#include "Database.h"

class WebServer {
private:
    Database& db;
    httplib::Server svr;

    // Вспомогательная функция для отдачи HTML-файлов
    void setupStaticFiles();

public:
    WebServer(Database& database);
    void run();
};