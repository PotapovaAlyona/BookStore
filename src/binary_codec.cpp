#include "binary_codec.h"

#include <QByteArray>

#include <stdexcept>

using namespace std;

namespace bookstore
{

static constexpr quint32 MaxTitleBytes = 256;

static void ensureStreamOk(
    const QDataStream& stream,
    const char* errorMessage)
{
    if (stream.status() != QDataStream::Ok)
    {
        throw runtime_error(errorMessage);
    }
}

static void writeHeader(QIODevice& device, const QByteArray& header)
{
    if (device.write(header.constData(), header.size()) != header.size())
    {
        throw runtime_error(
            "Не удалось записать заголовок бинарного файла.");
    }
}

static void verifyHeader(
    QIODevice& device,
    const QByteArray& expectedHeader)
{
    const QByteArray actualHeader = device.read(expectedHeader.size());

    if (actualHeader.size() != expectedHeader.size())
    {
        throw runtime_error(
            "Файл пуст или его заголовок повреждён.");
    }

    if (actualHeader != expectedHeader)
    {
        throw runtime_error(
            "Файл имеет неверный формат или относится к другому типу данных.");
    }
}

static void writeText(QDataStream& stream, const QString& text)
{
    const QByteArray utf8 = text.toUtf8();

    if (utf8.isEmpty()
        || utf8.size() > static_cast<int>(MaxTitleBytes))
    {
        throw runtime_error(
            "Наименование книги имеет недопустимую длину.");
    }

    stream << static_cast<quint32>(utf8.size());
    ensureStreamOk(stream, "Не удалось записать длину наименования.");

    if (stream.writeRawData(utf8.constData(), utf8.size()) != utf8.size())
    {
        throw runtime_error(
            "Не удалось полностью записать наименование книги.");
    }

    ensureStreamOk(stream, "Ошибка записи наименования книги.");
}

static QString readText(QDataStream& stream)
{
    quint32 byteCount = 0;
    stream >> byteCount;

    ensureStreamOk(stream, "Не удалось прочитать длину наименования.");

    if (byteCount == 0 || byteCount > MaxTitleBytes)
    {
        throw runtime_error(
            "В бинарном файле указана недопустимая длина наименования.");
    }

    QByteArray utf8(static_cast<int>(byteCount), '\0');

    if (stream.readRawData(utf8.data(), utf8.size()) != utf8.size())
    {
        throw runtime_error(
            "Бинарный файл повреждён: наименование записано не полностью.");
    }

    ensureStreamOk(stream, "Ошибка чтения наименования книги.");

    const QString title = QString::fromUtf8(utf8);

    if (title.toUtf8() != utf8)
    {
        throw runtime_error(
            "Бинарный файл повреждён: наименование не является корректным UTF-8.");
    }

    return title;
}

void BinaryCodec::configureStream(QDataStream& stream)
{
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setVersion(QDataStream::Qt_6_0);
    stream.setFloatingPointPrecision(QDataStream::DoublePrecision);
}

void BinaryCodec::writeBooksHeader(QIODevice& device)
{
    writeHeader(device, QByteArray("BKS1", 4));
}

void BinaryCodec::verifyBooksHeader(QIODevice& device)
{
    verifyHeader(device, QByteArray("BKS1", 4));
}

void BinaryCodec::writeSelectedHeader(QIODevice& device)
{
    writeHeader(device, QByteArray("SEL1", 4));
}

void BinaryCodec::verifySelectedHeader(QIODevice& device)
{
    verifyHeader(device, QByteArray("SEL1", 4));
}

void BinaryCodec::writeBook(QDataStream& stream, const Book& book)
{
    book.validate();

    stream << static_cast<qint32>(book.inventoryNumber);
    ensureStreamOk(stream, "Не удалось записать инвентарный номер.");

    writeText(stream, book.title);

    stream << book.price
           << static_cast<quint8>(book.isInStore ? 1 : 0);

    ensureStreamOk(stream, "Не удалось записать данные книги.");
}

Book BinaryCodec::readBook(QDataStream& stream)
{
    qint32 inventoryNumber = 0;
    stream >> inventoryNumber;

    ensureStreamOk(stream, "Не удалось прочитать инвентарный номер.");

    const QString title = readText(stream);

    double price = 0.0;
    quint8 availability = 0;

    stream >> price >> availability;

    ensureStreamOk(stream, "Не удалось прочитать данные книги.");

    if (availability > 1)
    {
        throw runtime_error(
            "Бинарный файл повреждён: неверное значение наличия.");
    }

    Book book;
    book.inventoryNumber = static_cast<int>(inventoryNumber);
    book.title = title;
    book.price = price;
    book.isInStore = (availability == 1);
    book.validate();

    return book;
}

void BinaryCodec::writeSelectedBook(
    QDataStream& stream,
    const SelectedBook& book)
{
    book.validate();

    stream << static_cast<qint32>(book.inventoryNumber);
    ensureStreamOk(stream, "Не удалось записать инвентарный номер.");

    writeText(stream, book.title);

    stream << static_cast<quint8>(book.isInStore ? 1 : 0);
    ensureStreamOk(stream, "Не удалось записать факт наличия.");
}

SelectedBook BinaryCodec::readSelectedBook(QDataStream& stream)
{
    qint32 inventoryNumber = 0;
    stream >> inventoryNumber;

    ensureStreamOk(stream, "Не удалось прочитать инвентарный номер.");

    const QString title = readText(stream);

    quint8 availability = 0;
    stream >> availability;

    ensureStreamOk(stream, "Не удалось прочитать факт наличия.");

    if (availability > 1)
    {
        throw runtime_error(
            "Второй файл повреждён: неверное значение наличия.");
    }

    SelectedBook book;
    book.inventoryNumber = static_cast<int>(inventoryNumber);
    book.title = title;
    book.isInStore = (availability == 1);
    book.validate();

    return book;}
}
