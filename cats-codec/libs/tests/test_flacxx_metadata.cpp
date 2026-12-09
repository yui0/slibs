/*
 * Copyright © 2026 Yuichiro Nakada / Project cats-codec
 *
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 *
 * SPDX-License-Identifier: MPL-2.0
 */
#include <FLAC++/encoder.h>
#include <FLAC++/metadata.h>
#include <cassert>
#include <cstdio>
#include <cstring>
#include <vector>

using namespace FLAC::Metadata;

int main()
{
  const char *path = "/tmp/cats_xx_meta.flac";
  {
    FLAC::Encoder::File enc;
    enc.set_channels(1);
    enc.set_bits_per_sample(16);
    enc.set_sample_rate(8000);
    VorbisComment vc;
    assert(vc.is_valid());
    assert(vc.append_comment(VorbisComment::Entry("TITLE", "cat")));
    Padding pad(500);
    ::FLAC__StreamMetadata *m[2] = {const_cast< ::FLAC__StreamMetadata *>(static_cast<const ::FLAC__StreamMetadata *>(vc)),
                                    const_cast< ::FLAC__StreamMetadata *>(static_cast<const ::FLAC__StreamMetadata *>(pad))};
    assert(enc.set_metadata(m, 2));
    assert(enc.init(path) == FLAC__STREAM_ENCODER_INIT_STATUS_OK);
    std::vector<FLAC__int32> pcm(4000);
    for (size_t i = 0; i < pcm.size(); i++) pcm[i] = (FLAC__int32)(i % 200) * 50 - 5000;
    const FLAC__int32 *p = pcm.data();
    assert(enc.process(&p, pcm.size()));
    assert(enc.finish());
  }
  VorbisComment::Entry e("Artist", "neko");
  assert(e.is_valid() && !std::strcmp(e.get_field(), "Artist=neko") && !std::strcmp(e.get_field_name(), "Artist") &&
         e.get_field_value_length() == 4);
  assert(e.set_field_value("inu") && !std::strcmp(e.get_field(), "Artist=inu"));
  VorbisComment::Entry copy(e);
  assert(copy.is_valid() && !std::strcmp(copy.get_field_value(), "inu"));
  assert(!VorbisComment::Entry("no equals sign").is_valid());
  assert(!VorbisComment::Entry("bad=name", "x").is_valid());

  StreamInfo si;
  assert(get_streaminfo(path, si) && si.get_sample_rate() == 8000 && si.get_total_samples() == 4000);
  VorbisComment tags;
  assert(get_tags(path, tags) && tags.get_num_comments() == 1 && !std::strcmp(tags.get_comment(0).get_field_value(), "cat"));
  assert(!tags.get_comment(5).is_valid());
  VorbisComment *tags2 = 0;
  assert(get_tags(path, tags2) && tags2 && *tags2 == tags);
  delete tags2;

  Chain chain;
  assert(chain.is_valid() && chain.read(path));
  Iterator it;
  it.init(chain);
  assert(it.get_block_type() == FLAC__METADATA_TYPE_STREAMINFO);
  assert(it.next());
  Prototype *block = it.get_block();
  assert(block && block->get_type() == FLAC__METADATA_TYPE_VORBIS_COMMENT);
  VorbisComment *vc = static_cast<VorbisComment *>(block);
  assert(vc->append_comment(e));
  delete block;  /* a reference wrapper must not free the chain's object */
  Application *app = new Application();
  assert(app->set_data(reinterpret_cast<const FLAC__byte *>("xyz"), 3));
  assert(it.insert_block_after(app));
  assert(chain.check_if_tempfile_needed(true) == false);
  assert(chain.write(true, false));
  delete app;

  SimpleIterator simple;
  assert(simple.is_valid() && simple.init(path, true, false));
  int blocks = 0, apps = 0;
  do {
    blocks++;
    if (simple.get_block_type() == FLAC__METADATA_TYPE_APPLICATION) apps++;
  } while (simple.next());
  assert(blocks == 4 && apps == 1);
  assert(!std::strcmp(SimpleIterator::Status(simple.status()).as_cstring(), "FLAC__METADATA_SIMPLE_ITERATOR_STATUS_OK"));

  Prototype *c = clone(&tags);
  assert(c && *c == tags);
  delete c;
  std::remove(path);
  std::puts("flacxx metadata ok");
  return 0;
}
