/*
 * database.c - CDatabase, 1ac90-1b94c: the archive INTRODT1.DAT.
 *
 * File layout: header (0x16 bytes), count x DbEntry, then the members, stored
 * as they are, back to back and in table order.
 */
#include "exo.h"

static const char *const s_database_errors[] = {            /* 53904 */
    "Can't open data file!", "Can't write on data file!",
    "Can't read from data file!", "Datafile is not valid!",
    "Can't close data file!", "File name too long!", "Database is empty!",
    "File isn't in database!", "File is already in database!",
    "Files in database exceed MAX_FILES!", "Database isn't open!"
};
/* The codes used below do not always match the list above: "member not found"
 * is reported as 8 (already in database). */
enum { DB_CANT_OPEN, DB_CANT_WRITE, DB_CANT_READ, DB_NOT_VALID, DB_CANT_CLOSE,
       DB_NAME_TOO_LONG, DB_EMPTY, DB_ALREADY = 8, DB_NOT_OPEN = 10 };

#define TABLE_BYTES   0x2400        /* 512 entries */
#define TABLE_ENTRIES 0x200
#define TEMP_NAME     "~TEMP.DAT"

static int Fail(CDatabase *self, int code)
{
    self->base.error = code;
    return 0;
}

/* 1ac90 */
CDatabase *CDatabase_Construct(CDatabase *self)
{
    CError_Construct(&self->base, "CDataBase", s_database_errors);
    self->header = (DbHeader *)malloc(sizeof(DbHeader));
    self->header->is_open = 0;
    return self;
}

/* 1accc - leaves the file to the run time library */
void CDatabase_Destruct(CDatabase *self)
{
    if (self->header->is_open)
        free(self->header->entries);
    free(self->header);
}

/* 1acec - a missing or empty file becomes a new database */
int CDatabase_Open(CDatabase *self, const char *filename)
{
    DbHeader *h = self->header;
    long size;

    h->file = fopen(filename, "rb+");
    if (!h->file) {
        h->file = fopen(filename, "wb");
        if (!h->file)
            return Fail(self, DB_CANT_OPEN);
    }
    if (fseek(h->file, 0, SEEK_END) != 0 || (size = ftell(h->file)) == -1)
        return Fail(self, DB_CANT_OPEN);
    fseek(h->file, 0, SEEK_SET);
    strcpy(h->filename, filename);
    h->entries = (DbEntry *)malloc(TABLE_BYTES);
    memset(h->entries, 0, TABLE_BYTES);

    if (size == 0) {
        h->magic = DB_MAGIC;
        h->max_files = DB_MAX_FILES;
        h->count = 0;
        h->reserved1 = 0;
        h->reserved2 = 0;
        h->reserved3 = 0;
        if (fwrite(h, DB_HEADER_SIZE, 1, h->file) != 1)
            return Fail(self, DB_CANT_WRITE);
    } else {
        int n = fread(h, DB_HEADER_SIZE, 1, h->file);

        if (n == 0)
            return Fail(self, DB_CANT_READ);
        if (n != 1)
            return Fail(self, DB_NOT_VALID);
        if (h->magic != DB_MAGIC || h->max_files > DB_MAX_FILES ||
            h->count > TABLE_ENTRIES || h->count < 0)
            return Fail(self, DB_CANT_READ);
        if (h->count > 0 &&
            (int)fread(h->entries, sizeof(DbEntry), h->count, h->file) != h->count)
            return Fail(self, DB_CANT_READ);
    }
    h->is_open = 1;
    return 1;
}

/* 1aee8 - never called */
int CDatabase_Close(CDatabase *self)
{
    if (fclose(self->header->file) == -1)
        return Fail(self, DB_CANT_CLOSE);
    self->header->is_open = 0;
    free(self->header->entries);
    return 1;
}

/* 1af24 - size 0 reads up to the end of the member.  When no database is open
 * the name is taken as a file on disk. */
int CDatabase_Read(CDatabase *self, const char *name, void *buf, int size, int offset)
{
    DbHeader *h = self->header;
    int i, pos = 0;

    if (strlen(name) >= DB_NAME_LEN)
        return Fail(self, DB_NAME_TOO_LONG);

    if (!h->is_open) {
        FILE *f = fopen(name, "rb");
        long len;

        if (!f)
            return Fail(self, DB_CANT_OPEN);
        if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) == -1)
            return Fail(self, DB_CANT_OPEN);
        if (offset > len)
            return Fail(self, DB_NOT_VALID);
        fseek(f, offset, SEEK_SET);
        if (size == 0 || size > len - offset)
            size = len - offset;
        if (fread(buf, size, 1, f) != 1)
            return Fail(self, DB_CANT_READ);
        fclose(f);
        return 1;
    }

    if (h->count == 0)
        return Fail(self, DB_EMPTY);
    for (i = 0; ; i++) {
        if (i >= h->count)
            return Fail(self, DB_ALREADY);
        if (Name_Equal(h->entries[i].name, name))
            break;
        pos += h->entries[i].size;
    }
    if (fseek(h->file, offset + h->count * sizeof(DbEntry) + DB_HEADER_SIZE + pos,
              SEEK_SET) != 0)
        return Fail(self, DB_CANT_READ);
    if (size == 0 || size > h->entries[i].size - offset)
        size = h->entries[i].size - offset;
    if (fread(buf, size, 1, h->file) != 1)
        return Fail(self, DB_CANT_READ);
    return 1;
}

/* 1b17c - 0 if the member does not exist */
int CDatabase_FileSize(CDatabase *self, const char *name)
{
    DbHeader *h = self->header;
    FILE *f;
    long len;
    int i;

    if (strlen(name) >= DB_NAME_LEN)
        return 0;
    if (h->is_open) {
        for (i = 0; i < h->count; i++)
            if (Name_Equal(h->entries[i].name, name))
                return h->entries[i].size;
        return 0;
    }
    f = fopen(name, "rb");
    if (!f)
        return Fail(self, DB_CANT_OPEN);
    if (fseek(f, 0, SEEK_END) != 0 || (len = ftell(f)) == -1)
        return Fail(self, DB_CANT_OPEN);
    fclose(f);
    return len;
}

/* 1b24c - never called by the intro (it is what the packing tool would use):
 * appends a file of the disk, rewriting the archive through ~TEMP.DAT */
int CDatabase_AddFile(CDatabase *self, const char *name)
{
    DbHeader *h = self->header;
    FILE *in, *out;
    long size;
    void *buf;
    int i, ok;

    if (strlen(name) >= DB_NAME_LEN)
        return Fail(self, DB_NAME_TOO_LONG);
    if (!h->is_open)
        return Fail(self, DB_NOT_OPEN);
    if (CDatabase_FileSize(self, name) != 0)        /* inlined */
        return Fail(self, DB_ALREADY);

    in = fopen(name, "rb");
    if (!in)
        return Fail(self, DB_CANT_OPEN);
    if (fseek(in, 0, SEEK_END) != 0 || (size = ftell(in)) == -1)
        return Fail(self, DB_CANT_OPEN);
    fseek(in, 0, SEEK_SET);

    h->count++;
    if (h->count > TABLE_ENTRIES)
        return Fail(self, DB_NOT_OPEN);             /* the wrong message */
    strcpy(h->entries[h->count - 1].name, name);
    h->entries[h->count - 1].size = size;

    out = fopen(TEMP_NAME, "wb");
    if (!out)
        return Fail(self, DB_CANT_OPEN);
    if (fwrite(h, DB_HEADER_SIZE, 1, out) != 1)
        return Fail(self, DB_CANT_WRITE);
    if ((int)fwrite(h->entries, sizeof(DbEntry), h->count, out) != h->count)
        return Fail(self, DB_CANT_WRITE);

    for (i = 0; i < h->count - 1; i++) {
        buf = malloc(h->entries[i].size);
        h->count--;                     /* the old file has one entry less */
        ok = CDatabase_Read(self, h->entries[i].name, buf, 0, 0);   /* inlined */
        if (!ok)
            return 0;
        h->count++;
        if (fwrite(buf, h->entries[i].size, 1, out) != 1)
            return Fail(self, DB_CANT_WRITE);
        free(buf);
    }
    buf = malloc(h->entries[i].size);
    if (fread(buf, h->entries[i].size, 1, in) != 1)
        return Fail(self, DB_CANT_READ);
    if (fwrite(buf, h->entries[i].size, 1, out) != 1)
        return Fail(self, DB_CANT_WRITE);
    free(buf);
    fclose(in);
    fclose(out);
    fclose(h->file);
    remove(h->filename);
    rename(TEMP_NAME, h->filename);
    h->file = fopen(h->filename, "rb+");
    if (!h->file)
        return Fail(self, DB_CANT_OPEN);
    return 1;
}

/* 1b948 - a stub in the original.  UNCERTAIN: the name; it just returns 0. */
int CDatabase_DeleteFile(CDatabase *self)
{
    (void)self;
    return 0;
}
