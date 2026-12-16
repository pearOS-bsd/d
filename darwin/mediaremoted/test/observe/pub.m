#import <Foundation/Foundation.h>
#import <MediaPlayer/MediaPlayer.h>
int main(){@autoreleasepool{
 MPNowPlayingInfoCenter*c=[MPNowPlayingInfoCenter defaultCenter];
 c.nowPlayingInfo=@{MPMediaItemPropertyTitle:@"Test Title",MPMediaItemPropertyArtist:@"Test Artist",MPMediaItemPropertyAlbumTitle:@"Test Album",MPMediaItemPropertyPlaybackDuration:@(200),MPNowPlayingInfoPropertyElapsedPlaybackTime:@(10),MPNowPlayingInfoPropertyPlaybackRate:@(1.0)};
 c.playbackState=MPNowPlayingPlaybackStatePlaying;
 [[MPRemoteCommandCenter sharedCommandCenter].playCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent*e){NSLog(@"PLAY");return MPRemoteCommandHandlerStatusSuccess;}];
 [[MPRemoteCommandCenter sharedCommandCenter].pauseCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent*e){NSLog(@"PAUSE");return MPRemoteCommandHandlerStatusSuccess;}];
 [[MPRemoteCommandCenter sharedCommandCenter].togglePlayPauseCommand addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent*e){NSLog(@"TOGGLE");return MPRemoteCommandHandlerStatusSuccess;}];
 [[NSRunLoop mainRunLoop] runUntilDate:[NSDate dateWithTimeIntervalSinceNow:14]];
}return 0;}
