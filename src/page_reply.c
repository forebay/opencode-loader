#include "page_reply.h"

#include "spisor/definition.h"

static void tell_reply(const terminal_writer *writer, const page_reply *reply) {
    static const terminal_key TAKE = {"enter", "take this"};
    terminal_row row = SPISOR_INIT(terminal_row);
    row.id = reply->row;
    row.label = reply->label;
    row.keys = &TAKE;
    row.key_count = 1;
    writer->row(writer->context, &row);
}

void tell_replies(const terminal_writer *writer, const page_reply *replies, size_t count) {
    terminal_column column = SPISOR_INIT(terminal_column);
    column.label = "What to do";
    writer->column(writer->context, &column);
    for (size_t index = 0; index < count; index++) {
        tell_reply(writer, &replies[index]);
    }
}
