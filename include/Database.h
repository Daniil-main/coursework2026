#pragma once
#include <sqlite3.h>
#include <string>
#include <vector>
#include "Product.h"
#include "User.h"

class Database {
private:
    sqlite3* db;
    std::string dbName;

public:
    Database(const std::string& name);
    ~Database();

    bool open();
    void close();
    bool initTables();
    bool createDefaultAdmin();
    bool switchDatabase(const std::string& newName);
    std::string getDbName() const { return dbName; }

    // Методы для работы с пользователями
    bool getUserByLogin(const std::string& login, User& outUser);
    bool addUser(const User& user);
    std::vector<User> getAllUsers();
    bool deleteUser(int id);
    bool updateUserRole(int id, int newRole);
    bool updateUser(int id, const std::string& login, const std::string& passwordHash, int role);

    // Методы для работы с товарами
    bool addProduct(const Product& product);
    std::vector<Product> getAllProducts();
    bool deleteProduct(int id);
    bool updateProduct(const Product& product);

    sqlite3* getRawHandle() { return db; }
};