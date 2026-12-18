"""Write tests/input/tour_mNN.txt: one scripted tour per Quick mission (0 = Battle Simulator, 1-12 missions).

Each tour: Single player -> Quick mission mode -> mission N -> Guarded risk -> intro -> briefing (A) ->
a minute of play that shows as much of the level and the game's screens as a script can: walk and look
around in every direction, aim, fire, throw/switch, the d-pad screens (cross-com, vision modes), the pause
menu, then quit. Run with --graw2_test_all_missions=true (campaign/src/graw2_ai_hooks.cpp).

usage: python tools/make_tours.py
"""
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
NAMES = ['Battle Simulator'] + [f'mission {i}' for i in range(1, 13)]


def tour(n):
    s = [f'# Tour of Quick mission {n} ({NAMES[n]}), made by tools/make_tours.py. Needs --graw2_test_all_missions=true.',
         '0      log tour start',
         # Wait for the Single player menu (its highlighted first row): a cold start spends seconds
         # building pipelines before the first frame, and script time counts from process start.
         '+0     waitpixel 300 196 184 92 65 45 90000',
         '+1500  press DOWN 150',
         '+800   press A 150',
         '+3000  log mission list']
    s += ['+500   press DOWN 150'] * n
    s += ['+800   snap list',
          '+300   press A 150',
          '+3000  press A 150',
          '+3000  log loading',
          # Load and intro cutscene untouched (A could skip it), a snap every 10 s; then A accepts the
          # briefing (in play A is a stance change, harmless).
          ]
    s += ['+10000 snap intro'] * 7
    # Loadout: team mates, weapons, summary (missions 1, 7 and 11 need more presses than the others).
    s += ['+500   press A 150', '+4000  snap loadout', '+300   press A 150', '+4000  press A 150',
          '+3000  press A 150', '+3000  press A 150', '+3000  press A 150', '+3000  snap play_a']
    s += ['+500   snap play0', '+500   log play']
    # Play: look all round, walk, aim, fire, switch, d-pad screens, pause menu.
    for x, y in ((1, 0), (-1, 0), (0, 0.6), (0, -0.6)):
        s.append(f'+300   stick R {x} {y} 2500')
        s.append('+2600  snap look')
    s += ['+300   stick L 0 1 4000', '+0     stick R 0.4 0 4000', '+4200  snap walk',
          '+300   stick L 0 -1 3000', '+3200  snap back',
          '+300   trigger L 1 2500', '+1200  snap aim', '+0     trigger R 1 1000', '+1400  snap fire',
          '+300   trigger R 1 1500', '+1700  press Y 150', '+1500  snap switch',
          '+300   press X 150', '+2000  snap reload']
    for b in ('UP', 'DOWN', 'LEFT', 'RIGHT'):
        s += [f'+500   press {b} 150', f'+1500  snap dpad_{b.lower()}', f'+500   press {b} 150']
    s += ['+500   press BACK 150', '+2000  snap back_screen', '+500   press BACK 150',
          '+1000  press LB 150', '+1500  snap lb', '+500   press LB 150',
          '+1000  press START 150', '+2000  snap pause', '+300   press DOWN 150', '+800   snap pause2',
          '+300   press START 150', '+2000  stick R 1 0 3000', '+3200  snap end', '+1000  quit']
    k = 0
    for i, line in enumerate(s):
        if ' snap ' in line:
            head, name = line.rsplit(' ', 1)
            s[i] = f'{head} {k:02d}_{name}'
            k += 1
    return '\n'.join(s) + '\n'


def main():
    for n in range(len(NAMES)):
        path = os.path.join(ROOT, 'tests', 'input', f'tour_m{n:02d}.txt')
        with open(path, 'w', newline='\n') as f:
            f.write(tour(n))
    print(f'{len(NAMES)} tours written')


if __name__ == '__main__':
    main()
