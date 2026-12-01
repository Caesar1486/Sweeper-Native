# Sweeper

LeviLamina 服务端 mod。定时把每个维度里堆过头的掉落物清掉一部分，需要的话也能清生物。

写它的理由很朴素：生存服开久了，总有人把一整箱腐肉倒在地下，或者刷怪塔漏怪把区块塞满实体，TPS 一路往下掉。手动 `/kill @e[type=item]` 又太狠，玩家刚扔在地上的东西也一起没了。所以这里改成"超量才清、从最远的开始清、玩家脚边不动"。

## 安装

1. 服务端先装好 LeviLamina 26.60.x，没有它这个 mod 加载不了
2. 把压缩包里的 `Sweeper/` 整个目录放进服务端的 `mods/`
3. 启动服务器。第一次启动会在 `mods/Sweeper/config.json` 写一份默认配置

装完目录是这样的：

```
mods/
└── Sweeper/
    ├── Sweeper.dll
    ├── manifest.json
    └── config.json      ← 首次启动后才有
```

启动日志里能看到 `Sweeper 已启用` 和一行配置快照，看不到就是没加载上，先检查 LeviLamina 版本对不对。

## 配置

文件是 `mods/Sweeper/config.json`。改完在控制台或游戏里执行 `/sweep reload`，不用重启服务器。

| 键 | 默认值 | 说明 |
| --- | --- | --- |
| `enabled` | `true` | 总开关，关掉后定时清理不再触发，命令还能用 |
| `intervalSeconds` | `300` | 多少秒清一次，允许范围 10–86400 |
| `maxItemsPerDimension` | `200` | 每个维度最多留多少个掉落物。写 `0` 表示不清理掉落物 |
| `maxMobsPerDimension` | `120` | 每个维度最多留多少只生物。写 `0` 表示不清理生物 |
| `cleanMobs` | `false` | 生物清理总开关。默认关，因为清怪比清物品危险得多 |
| `protectRadius` | `16` | 玩家周围多少格内一律不动，单位是格。写 `0` 关掉这层保护 |
| `keepNameTagged` | `true` | 有名字牌的生物保留，宠物和村民交易点靠这个 |
| `keepTamed` | `true` | 已驯服的生物保留 |
| `whitelist` | 村民、铁傀儡、流浪商人 | 按实体类型名保留，写 `minecraft:` 开头的完整名。掉落物和生物都认这个名单，想留住某类特殊掉落物（比如 `minecraft:nether_star`）也可以写进来 |
| `dimensions` | 空 | 只清理哪些维度，`0` 主世界 / `1` 下界 / `2` 末地。空数组表示全部 |
| `announce` | `true` | 清完之后在游戏里广播一条，说明清了几个 |

两处容易踩的坑：

- 上限写成 `0` 是"这一类不清"，不是"清到 0 个"。想彻底停掉清理用 `enabled: false`，别把两个上限都写 0 再指望它照常跑
- `dimensions` 写错（比如写个 `3`）会被丢掉，日志里会提示，不会把整份配置回退成默认值

数值写错不会让服务器崩：超范围的会被钳到边界，写 `300.0` 这种小数也能识别，文件不是合法 JSON 就整份回退默认并在日志里报错。

配置是"先写 `.tmp` 再改名"落盘的，服务器正好在写的时候崩了也不会留半个 JSON 让你下次启动吃默认值。

## 命令

| 命令 | 作用 |
| --- | --- |
| `/sweep` | 列出可用子命令 |
| `/sweep status` | 当前开关、间隔、上限、保护半径、参与清理的维度、保护规则 |
| `/sweep now` | 立刻清一次，顺便验证配置有没有生效；清完计时会归零，不会被紧接着的定时清重复扫一遍 |
| `/sweep reload` | 重新读 `config.json` |

权限是 `GameDirectors`，OP 和后台控制台都能用。

## 清理的判定顺序

每次执行（不管定时还是手动）都走同一段逻辑：

1. 把所有玩家按维度记下来，后面算距离要用
2. 遍历实体，跳过玩家自己
3. 维度不在 `dimensions` 里的直接跳过
4. 掉落物按 `Item` 类别识别，生物按 `Mob` 类别识别，两类分开统计
5. `cleanMobs` 关着的话，生物一只都不碰
6. 算每个实体到同维度最近玩家的距离（平方距离，不开方）
7. 距离在 `protectRadius` 以内的，标记为保护
8. 生物额外看三条：类型在白名单里、有名字牌、已驯服，命中任一就保护；玩家正骑着或坐在上面的（马、船、矿车）也保护，不然人会从半空掉下来
9. 每个维度里，用"总数 - 上限"算出该清几个，然后按距离从远到近挑，受保护的不参与。挑的过程只做 `nth_element`，不清的实体不参与排序
10. 挑中的调 `despawn()`

所以它不会碰玩家身边的东西，也不会因为某个玩家在末地就把主世界的物品清光。

## 已知限制

- **不看物品价值**。附魔钻石剑和腐肉在它眼里一样，都是"item"。真要紧的东西别随手扔地上，或者把 `protectRadius` 调大
- **清掉就是没了**，`despawn()` 不产生掉落物，也不会进回收站
- **按实体数量算，不按堆叠**。64 个一组的腐肉和 1 个钻石算两个实体
- **玩家旁边长期不清**。有人挂机在刷怪塔边上，那一带就会一直堆着，这是保护半径的代价
- **只认 `Item` 和 `Mob` 两个类别**。经验球、画这类不算 mob 的实体碰不到，打开 `cleanMobs` 之前先拿 `/sweep status` 看一眼你那个版本里都有什么
- 每个维度独立算上限，三个维度加起来可能是上限的三倍

## 从源码构建

需要 Windows，工具链是 xmake + clang-cl，LeviLamina 会作为包自动拉下来编一遍（第一次要等几分钟）：

```
xmake f -y -p windows -a x64 -m release --toolchain=clang-cl
xmake -y
```

产物在 `bin/`，`xmake` 会自动打包成 `Sweeper/` 目录。

纯逻辑部分不依赖 LeviLamina，Linux 上就能跑。核心规则和配置读写、清理流程分三组测试，其中 `tests/stub` 是几份最小化的假 LL 头，用来在没有 SDK 的机器上跑 domain 层：

```
g++ -std=c++20 -I src tests/core_tests.cpp src/core/*.cpp -o core && ./core
sudo apt install nlohmann-json3-dev
g++ -std=c++20 -I src -I tests/stub tests/config_tests.cpp src/infra/SweepConfig.cpp src/infra/Log.cpp src/core/SweepRules.cpp -o cfg && ./cfg
g++ -std=c++20 -I src -I tests/stub tests/domain_tests.cpp src/domain/Sweeper.cpp src/infra/SweepConfig.cpp src/infra/Log.cpp src/core/SweepRules.cpp -o dom && ./dom
```

## 版本

当前 2.0.0，对应 LeviLamina 26.60.x。

## 许可

LGPL-3.0，见 `LICENSE`。
