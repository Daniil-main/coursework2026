#pragma once
#include <string>

class Product {
public:
    int id;
    std::string name;
    int quantity;
    double price;
    std::string arrivalDate; // ДД.ММ.ГГГГ
    std::string registeredBy;

    Product() : id(0), quantity(0), price(0.0) {}
};