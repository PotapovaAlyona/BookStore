#pragma once
#include "book.h"
#include <QDataStream>
#include <QIODevice>
namespace bookstore{
class BinaryCodec final{
public:
    static void configureStream(QDataStream& stream);

    static void writeBooksHeader(QIODevice& device);
    static void verifyBooksHeader(QIODevice& device);

    static void writeSelectedHeader(QIODevice& device);
    static void verifySelectedHeader(QIODevice& device);

    static void writeBook(QDataStream& stream, const Book& book);
    static Book readBook(QDataStream& stream);

    static void writeSelectedBook(QDataStream& stream, const SelectedBook& book);

    static SelectedBook readSelectedBook(QDataStream& stream);
};
} 
