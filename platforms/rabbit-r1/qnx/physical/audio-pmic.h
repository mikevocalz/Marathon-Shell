#pragma once
/* Only the existing WACS2 owner may implement these callbacks. */
int r1_codec_write(void *,unsigned reg,unsigned mask,unsigned value);
int r1_codec_trim(void *,unsigned reg);
int r1_codec_power(void *,int on);
