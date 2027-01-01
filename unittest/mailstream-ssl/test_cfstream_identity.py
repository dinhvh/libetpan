#!/usr/bin/env python3
"""Exercise CFStream's actual peer-name setter with a mocked owning stream.

This checks identity ownership without requiring an Apple SDK or live server.
It does not substitute for native CFNetwork trust tests.
"""
import os
from pathlib import Path
import shlex
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2]
source = (root / 'src/data-types/mailstream_cfstream.c').read_text()
start = source.index('void mailstream_cfstream_set_ssl_peer_name(')
end = source.index('void mailstream_cfstream_set_ssl_is_server(', start)
fixture = r'''

#define _POSIX_C_SOURCE 200809L
#define HAVE_CFNETWORK 1
#include <stdlib.h>
#include <string.h>
#include <assert.h>
struct mailstream_cfstream_data {
  char * ssl_peer_name;
  char * endpoint_name;
};

typedef struct {
  void * data;
} mailstream_low;
typedef struct {
  mailstream_low * low;
} mailstream;
static char * endpoint;

static void checked_free(void * pointer)
{
  assert(pointer !=
         endpoint); /* SNI updates must never release endpoint identity. */
  free(pointer);
}

#define free checked_free
'''
fixture += source[start:end]
fixture += r'''

#undef free
int main(void)
{
  struct mailstream_cfstream_data data = {0};
  mailstream_low low = {&data};
  mailstream stream = {&low};
  endpoint = data.endpoint_name = strdup("original.example");
  assert(endpoint);
  mailstream_cfstream_set_ssl_peer_name(&stream, "sni.example");
  assert(!strcmp(data.ssl_peer_name, "sni.example"));
  mailstream_cfstream_set_ssl_peer_name(&stream, "second.example");
  mailstream_cfstream_set_ssl_peer_name(&stream, NULL);
  assert(!data.ssl_peer_name && data.endpoint_name == endpoint);
  assert(!strcmp(endpoint, "original.example"));
  free(endpoint);
  return 0;
}
'''
with tempfile.TemporaryDirectory(prefix='libetpan-cfstream-identity-') as temporary:
    c_file = Path(temporary) / 'test.c'
    binary = Path(temporary) / 'test'
    c_file.write_text(fixture)
    subprocess.run(shlex.split(os.environ.get('CC', 'cc')) + [
        '-std=c99', '-Wall', '-Wextra', '-Werror', str(c_file), '-o', str(binary)
    ], check=True)
    subprocess.run([str(binary)], check=True)
print('CFStream endpoint identity ownership passed')
