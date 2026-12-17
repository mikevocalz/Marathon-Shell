#ifndef MARATHON_CAMERA_PUBLISHER_H
#define MARATHON_CAMERA_PUBLISHER_H
#include "board.h"
#include "channel.h"
/* Start only after the board owner has admitted this camera service.
 * The worker is the sole owner of the mapping. No physical address is
 * exported to the Qt session. All methods run on the same worker. */
struct camera_channel *camera_publish(void);
int capture_request(struct camera_channel *,struct r1_camera_board *);
/* One fresh board lease per photo. acquire returns zero when granted,
 * positive for a clean refusal, negative for uncertain ownership.
 * The board must remain allocated while quarantined. */
struct camera_worker {
  struct r1_camera_board board;
  void *ctx;
  int (*acquire)(void *,struct r1_camera_board *);
  int (*release)(void *,struct r1_camera_board *);
  int quarantined;
};
int camera_service_request(struct camera_channel *,struct camera_worker *);
int camera_retire(struct camera_channel *);
#endif
