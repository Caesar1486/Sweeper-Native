# Sweeper

LeviLamina 服务端 mod。按维度给掉落物和生物设个上限，超了就从最远的开始清，玩家脚边不动。

写它是因为生存服开久了总有那么几个地方会烂掉：有人把一整箱腐肉倒地下室，刷怪塔漏怪把区块塞满，TPS 一格一格往下掉。直接 `/kill @e[type=item]` 倒是干脆，玩家刚扔地上准备分赃的东西也一起没了，第二天群里就是一堆问号。所以这里只清超出的部分，而且优先清没人管的那些。

## 装

1. 服务端先有 LeviLamina 26.60.x，没有它这个 dll 加载不了
2. 解压，把 `Sweeper/` 整个目录放进 `mods/`
3. 起服。第一次起来会在 `mods/Sweeper/config.json` 写一份默认配置

装好长这样：

```
mods/
└── Sweeper/
    ├── Sweeper.dll
    ├── manifest.json
    └── config.json      ← 第一次启动才有
```

日志里能看到 `Sweeper 已启用` 和一行配置快照。看不到就是没加载上，先对一下 LeviLamina 版本。

## 配置

文件在 `mods/Sweeper/config.json`。改完 `/sweep reload`，不用重启。

| 键 | 默认 | 说明 |
| --- | --- | --- |
| `enabled` | `true` | 总开关。关掉只是不定时清了，命令照用 |
| `intervalSeconds` | `300` | 多少秒一次，10 到 86400 |
| `maxItemsPerDimension` | `200` | 每个维度最多留多少个掉落物。写 `0` 是不清掉落物 |
| `maxMobsPerDimension` | `120` | 每个维度最多留多少只生物。写 `0` 是不清生物 |
| `cleanMobs` | `false` | 生物要不要清。默认关，清怪比清物品危险得多 |
| `protectRadius` | `16` | 玩家周围多少格内不动，单位格。写 `0` 关掉这层 |
| `keepNameTagged` | `true` | 有名字牌的留着 |
| `keepTamed` | `true` | 驯服过的留着 |
| `whitelist` | 村民、铁傀儡、流浪商人 | 按实体类型名留。掉落物和生物都认这张表，想留某类特殊掉落物也能往上写 |
| `dimensions` | 空 | 只清哪些维度，`0` 主世界 `1` 下界 `2` 末地。空数组是全都清 |
| `announce` | `true` | 清完在游戏里播一条 |

容易踩的两个：

- 上限写 `0` 的意思是"这一类不归我管"，不是"给我清到零"。真想停清理就把 `enabled` 关了
- `dimensions` 里写个 `3` 会被丢掉并提示，不会把整份配置带回默认值

数字写歪了不会崩：越界的钳到边上，`300.0` 这种也认，文件不是合法 JSON 就整份回退默认，日志里会说。

配置落盘是先写 `.tmp` 再改名。服务器正好在写的时候被砍了，也不会留半个 JSON 让你下次启动吃默认值。

白名单里的类型名不用纠结有没有 `_v2`。基岩版村民的实体 id 其实是 `minecraft:villager_v2`，表里写 `minecraft:villager` 照样认，反过来写也一样。

## 命令

| 命令 | 干什么 |
| --- | --- |
| `/sweep` | 列子命令 |
| `/sweep status` | 开关、间隔、上限、保护半径、维度、保护规则，以及上次什么时候清的、清了多少 |
| `/sweep now` | 立刻清一次。清完下一次定时往后推，不会前脚清完后脚又来一遍 |
| `/sweep reload` | 重读 config.json，顺便按新间隔重排下一次 |

权限 `GameDirectors`，OP 和控制台都能用。

## 它到底看什么

定时和手动走的是同一段，没有两条路：

1. 先把在线玩家按维度分好，后面算距离用
2. 遍历实体，玩家自己跳过
3. 维度不在 `dimensions` 里的直接不看了
4. 掉落物按 `Item` 类别认，生物按 `Mob` 认，两类分开数
5. `cleanMobs` 关着，生物一只都不碰
6. 每个实体算到同维度最近玩家的距离。算平方距离，不开方
7. 落在 `protectRadius` 以内的标记成保护
8. 生物多看三条：白名单里、有名字牌、驯服过，中一条就不动。玩家正骑着或坐着的（马、船、矿车）也不动，不然人是从半空掉下来的
9. 这一维度"总数减上限"就是该清几个，然后从最远的开始挑，受保护的不参与。挑的时候只做一次 `nth_element`，不打算清的都懒得排序
10. 挑中的调 `despawn()`

所以玩家脚边的东西不会被顺走，末地有人也不会把主世界的物品算进去。

## 已知的毛病

- **不看价值**。附魔钻石剑和腐肉在它眼里都是 item。贵重东西别往地上扔，或者把 `protectRadius` 拉大
- **清了就是没了**。`despawn()` 不掉落，没有回收站
- **按实体算不按堆叠**。一组 64 个腐肉和一个钻石，是两个实体
- **玩家旁边长期不清**。有人在刷怪塔底下挂机，那一带就会一直堆着。这是保护半径该付的价
- **只认 `Item` 和 `Mob`**。经验球、画、船这些碰不到。想治经验球得用别的
- **上限是按维度算的**，三个维度加起来能到三倍

定时器是按墙钟算的，不是数 tick。早先按 tick 数，结果 `ServerLevelTickEvent` 挂在 `ServerLevel::_subTick` 上，主世界、下界、末地各 tick 一次，同一帧进来三趟，300 秒变 100 秒。现在按时间戳比，顺便卡服的时候也不会越拖越歪。

## 自己编

要 Windows，xmake + clang-cl，LeviLamina 会当依赖自动拉下来编一遍，第一次慢：

```
xmake f -y -p windows -a x64 -m release --toolchain=clang-cl
xmake -y
```

产物在 `bin/`，xmake 会打成 `Sweeper/` 目录。

纯逻辑那部分不依赖 LeviLamina，Linux 上就能跑。`tests/stub` 是几份最小的假 LL 头，让 domain 层在没有 SDK 的机器上也能编：

```
g++ -std=c++20 -I src tests/core_tests.cpp src/core/*.cpp -o core && ./core
sudo apt install nlohmann-json3-dev
g++ -std=c++20 -I src -I tests/stub tests/config_tests.cpp src/infra/SweepConfig.cpp src/infra/Log.cpp src/core/SweepRules.cpp -o cfg && ./cfg
g++ -std=c++20 -I src -I tests/stub tests/domain_tests.cpp src/domain/Sweeper.cpp src/infra/SweepConfig.cpp src/infra/Log.cpp src/core/SweepRules.cpp -o dom && ./dom
g++ -std=c++20 -I src -I tests/stub tests/scenario_tests.cpp src/domain/Sweeper.cpp src/infra/SweepConfig.cpp src/infra/Log.cpp src/core/SweepRules.cpp -o scn && ./scn
```

最后那个不是断言的集合，是造一整片场地跑给你看：500 个掉落物里有 30 个在玩家脚边，上限 200，跑完还剩多少个、哪些没动；300 只僵尸混着村民和驯服的马，别把不该清的清了；三个维度各堆一堆，看上限到底按维度还是按全服算。它跑通了只能说明规则叠起来没走样，真机上还有 TPS 和区块加载这类事，替不了。

## 版本

2.0.1，对应 LeviLamina 26.60.x。

2.0.1 修的是 2.0.0 里几个只在真机上才冒头的问题：

- 配置里的 `protectRadius` 读进来被当成布尔值，写 24 实际按 1 格算，看着配了其实等于没配
- 自动清场的 tick 回调声明成 noexcept，里面漏一个异常就是 `std::terminate`，整服跟着走
- `/sweep now` 在关掉广播的时候会说"没人在线"，其实是不想播
- 配置写盘没 flush，磁盘满的时候检查不出来；坏掉的 JSON 只回退不备份，下次启动接着报同样的错

## 许可

LGPL-3.0，见 `LICENSE`。
