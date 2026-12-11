import AbilityConstant from '@ohos.app.ability.AbilityConstant';
import UIAbility from '@ohos.app.ability.UIAbility';
import Want from '@ohos.app.ability.Want';
import window from '@ohos.window';
import { runtimeHost } from '../host/RuntimeHost';

export default class EntryAbility extends UIAbility {
  onCreate(want: Want, launchParam: AbilityConstant.LaunchParam): void {
  }

  onWindowStageCreate(windowStage: window.WindowStage): void {
    windowStage.loadContent('pages/Index', (error) => {
      if (error.code) console.error(`SVKApp loadContent failed: ${error.code}`);
    });
  }

  onForeground(): void {
    runtimeHost.resume();
  }

  onBackground(): void {
    runtimeHost.pause();
  }

  onWindowStageDestroy(): void {
    runtimeHost.destroy();
  }
}
