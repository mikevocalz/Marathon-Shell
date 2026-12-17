#include "channel.h"
#include "publisher.h"
#include <string.h>
static int finish_request(struct camera_channel *c,enum r1_cam_result result) {
  c->result=result;
  if (result!=R1_CAM_OK) memset(c->pixels,0,sizeof c->pixels);
  if (result==R1_CAM_QUARANTINED) camera_put(&c->state,CAMERA_STOP);
  else if (!camera_claim(&c->state,CAMERA_CAPTURE,
                         result==R1_CAM_OK ? CAMERA_READY : CAMERA_FAILED)) {
    memset(c->pixels,0,sizeof c->pixels);
    if (!camera_claim(&c->state,CAMERA_ABANDONED,CAMERA_IDLE))
      camera_put(&c->state,CAMERA_STOP);
  }
  return 1;
}

/* One native worker. Caller owns the board lease and mapping. Never
 * recycle a quarantined lease or publish its pixels to the Qt reader. */
int capture_request(struct camera_channel *c, struct r1_camera_board *b) {
  if (!c || !b || camera_get(&c->magic)!=CAMERA_MAGIC ||
      !camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE)) return 0;
  unsigned front=c->front;
  if(front>1) return finish_request(c,R1_CAM_INVALID);
  b->facing=front?0:180;
  const enum r1_cam_result result=r1_board_capture(b,c->pixels,R1_WIDTH*R1_HEIGHT);
  return finish_request(c,result);
}

int camera_service_request(struct camera_channel *c,struct camera_worker *w) {
  if (!c || !w || !w->acquire || !w->release || w->quarantined ||
      camera_get(&c->magic)!=CAMERA_MAGIC ||
      !camera_claim(&c->state,CAMERA_REQUEST,CAMERA_CAPTURE)) return 0;
  unsigned front=c->front;
  if(front>1) return finish_request(c,R1_CAM_INVALID);
  memset(&w->board,0,sizeof w->board);
  int rc=w->acquire(w->ctx,&w->board);
  enum r1_cam_result result=R1_CAM_BUSY;
  if (!rc) {
    w->board.facing=front?0:180;
    if (camera_get(&c->state)==CAMERA_CAPTURE)
      result=r1_board_capture(&w->board,c->pixels,R1_WIDTH*R1_HEIGHT);
    if (result==R1_CAM_QUARANTINED || w->board.quarantined ||
        w->release(w->ctx,&w->board)) rc=-1;
  }
  if (rc<0) {
    w->quarantined=1;
    result=R1_CAM_QUARANTINED;
  }
  return finish_request(c,result);
}
