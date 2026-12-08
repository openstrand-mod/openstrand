#!/usr/bin/env python3
"""Two real copies: the guest sends its walking MULEs to the host's place with the game's forced destination
(`enemy_position_goal`). Usage: enemygoal_smoke.py TAG. The enemypos regression with ENEMYPOS_GOAL=1: see its text."""
import os, runpy
os.environ['ENEMYPOS_GOAL'] = '1'
runpy.run_path(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'enemypos_smoke.py'), run_name='__main__')
